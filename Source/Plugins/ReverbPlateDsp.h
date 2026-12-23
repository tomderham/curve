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

//==============================================================================
/**
    The Reverb's Plate: a studio steel plate, modeled from its vibration modes.

    The plate is a steel sheet of 2 m^2 (about 2 m x 1 m), 0.5 mm thick, under tension, driven at one point and
    picked up at two, one on each side of the driver at different distances. Its bending
    modes (about 26,000 below 20 kHz, about 1.3 per Hz at every frequency) are computed from
    the plate's physics, so what makes a plate sound like one follows from them: highs
    travel faster than lows (each echo is a falling chirp, and there are no discrete
    echoes), the response is as dense in the low mids as in the highs, and the two pickups
    are uncorrelated. Each mode decays at its own rate, so the decay follows the controls
    exactly, plus the plate's own loss, which rises with frequency (about 5 s at 500 Hz to
    1.5 s at 10 kHz, undamped, as published for the classic plate).

    Running 26,000 resonators at the sample rate would take a large share of a core, so they
    run in bands: a complex filterbank, four times oversampled, splits the input into bands
    about 750 Hz apart, each at about 3 kHz. Each mode is a complex one-pole in the band
    nearest it, where the bank is flat, so the bank needs no perfect reconstruction: only
    the modes come back out. The bank delays the plate by about 2.2 ms, which the Reverb
    takes off its pre-delay.

    No allocation after prepare(). The decay controls change the poles once per block (only
    while they move); frozen, the poles sit on the unit circle and each band's energy is
    held where it was.
*/
namespace ReverbDsp
{
namespace PlateModel
{
    // The plate: steel, 0.5 mm thick, 2 square metres, as on the classic studio plate. That one is
    // nominally 2 m x 1 m, but an exact 2:1 makes half the modes coincide in pairs, each pair ringing
    // as one mode 6 dB up, which a real plate's flaws split apart. Of the shapes with its area, this
    // one measured the most even across the guitar's range (80-330 Hz): its worst mode 8 dB over the
    // mids rather than 12 dB at 2:1.
    constexpr double lengthMetres = 2.07, widthMetres = 0.9662, thicknessMetres = 0.0005;
    constexpr double youngsModulus = 2.0e11, poissonRatio = 0.3, density = 7850.0;
    /** Not published. It only moves the modes below about 60 Hz. */
    constexpr double tensionNewtonsPerMetre = 700.0;

    constexpr double lowestHz = 20.0, highestHz = 20000.0;
    /** A real plate's flaws split modes that its ideal 2:1 shape makes coincide: each mode
        moves by up to this, a fifth of the mean spacing. */
    constexpr double jitterHz = 0.15;

    // The driver, off center (at the center every even mode is silent), and the two pickups
    // on either side of it at different distances (0.59 and 0.90 m), all off the low-order
    // nodal lines. As fractions of the length and the width.
    constexpr double driverX = 0.4153, driverY = 0.4467;
    constexpr double leftX = 0.1547, leftY = 0.6813;
    constexpr double rightX = 0.8462, rightY = 0.2879;

    /** A mode's gain at the driver and at each pickup is its shape there, raised to this power with
        its sign kept. At 1 (point contacts, strictly) a few modes come out far stronger than the
        rest, so the tail behaves like a fifth as many even modes: it rings on certain notes, beats
        and sounds phasey (most of all with drive in front). The square root evens them out to
        Modern's smoothness and keeps the signs, which carry the waves: the highs still arrive
        first. Lower still, the onset loses its sweep. */
    constexpr double shapePower = 0.5;

    /** The plate's own loss, as 1/RT60 added above 500 Hz, rising with frequency: undamped,
        5 s at 500 Hz falls to 1.5 s at 10 kHz. */
    constexpr double ownLossFromHz = 500.0;
    constexpr double ownLossPerHz = (1.0 / 1.5 - 1.0 / 5.0) / (10000.0 - 500.0);

    /** Level, set so the tail matches Modern's at the defaults for a mono source with music's
        spectrum (pink noise in both sides): the plate's highs are shorter, and its one driver takes
        the sides' average, so white noise or uncorrelated sides would set it about 4 dB too loud. */
    constexpr double outputLevel = 0.0153;

    // The filterbank: bands about 750 Hz apart, four times oversampled, an 80 dB Kaiser prototype
    constexpr double bandSpacingHz = 750.0;
    constexpr int oversampling = 4;
    constexpr double stopbandDb = 80.0;
}

class Plate
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        designBank();
        buildModes();
        reset();
    }

    /** Clears the plate; the decay jumps to its targets. */
    void reset() noexcept
    {
        std::fill (history.begin(), history.end(), 0.0f);
        std::fill (overlapLeft.begin(), overlapLeft.end(), 0.0f);
        std::fill (overlapRight.begin(), overlapRight.end(), 0.0f);
        std::fill (stateRe.begin(), stateRe.end(), 0.0f);
        std::fill (stateIm.begin(), stateIm.end(), 0.0f);
        historyIndex = overlapIndex = phase = frameTime = 0;
        holdValid = false;
        settle();
    }

    /** The plate's delay through the bank, in samples. */
    int delaySamples() const noexcept    { return taps - 1; }

    /** The decay: rt60 through the mids, the lows and highs as shares of it. Frozen, every mode
        is lossless. Takes effect at the next updateDecay(). */
    void setDecay (double rt60, double lowShare, double highShare, bool frozen) noexcept
    {
        const double rt = std::clamp (rt60, 0.05, 100.0);
        targetRate[0] = frozen ? 0.0 : 1.0 / (rt * std::clamp (lowShare, 0.05, 2.0));
        targetRate[1] = frozen ? 0.0 : 1.0 / rt;
        targetRate[2] = frozen ? 0.0 : 1.0 / (rt * std::clamp (highShare, 0.05, 2.0));
        targetRate[3] = frozen ? 0.0 : 1.0;     // the plate's own loss
    }

    /** Glides the decay toward its targets over a block (20 ms), and sets the poles if it moved. */
    void updateDecay (int numSamples) noexcept
    {
        const double k = 1.0 - std::exp (-(double) numSamples / (0.02 * sampleRate));
        bool moved = false;
        for (size_t i = 0; i < rate.size(); ++i)
        {
            if (equal (rate[i], targetRate[i]))
                continue;
            rate[i] += k * (targetRate[i] - rate[i]);
            if (std::abs (rate[i] - targetRate[i]) < 1.0e-4 * std::max (1.0, targetRate[i]))
                rate[i] = targetRate[i];
            moved = true;
        }
        if (moved)
            setPoles();
    }

    /** Jumps the decay to its targets. */
    void settle() noexcept
    {
        if (polesSet && settled())
            return;
        rate = targetRate;
        setPoles();
    }

    /** While held (frozen, with the input closed), each band's energy stays where it was. */
    void setHolding (bool shouldHold) noexcept
    {
        holding = shouldHold && settled() && ! (targetRate[1] > 0.0);     // frozen: every rate 0
        if (! holding)
            holdValid = false;
    }

    /** One sample in (the driver), two out (the pickups). */
    void process (float x, float& left, float& right) noexcept
    {
        history[(size_t) historyIndex] = x;
        historyIndex = (historyIndex + 1) & historyMask;

        if (phase == 0)
            frame();
        phase = phase + 1 == decimation ? 0 : phase + 1;

        left = overlapLeft[(size_t) overlapIndex];
        right = overlapRight[(size_t) overlapIndex];
        overlapLeft[(size_t) overlapIndex] = overlapRight[(size_t) overlapIndex] = 0.0f;
        overlapIndex = (overlapIndex + 1) & overlapMask;
    }

    int channelCount() const noexcept  { return channels; }
    size_t modeCount() const noexcept  { return modeHz.size(); }     // with the padding's silent modes

    /** A mode as a full-rate filter would have it: impulse response left cos(2 pi hz t) e^{-perSecond t}
        (and right), for checking the bank against. */
    struct ModeInfo { double hz, left, right, perSecond; };
    ModeInfo mode (size_t i) const noexcept
    {
        const double radius = std::sqrt ((double) poleRe[i] * poleRe[i] + (double) poleIm[i] * poleIm[i]);
        const double amplitude = 2.0 * input[i] / decimation;
        return { modeHz[i], amplitude * outLeft[i], amplitude * outRight[i],
                 radius > 0.0 ? -std::log (radius) * sampleRate / decimation : 0.0 };
    }

private:
    struct Band { int k = 0; size_t begin = 0, end = 0; float holdEnergy = 0.0f; };

    //==============================================================================
    void designBank()
    {
        // Channels: a power of two that keeps the bands about 750 Hz apart at any rate
        channels = 64;
        while (sampleRate / channels > 1.5 * PlateModel::bandSpacingHz && channels < 1024)
            channels *= 2;
        while (sampleRate / channels < 0.75 * PlateModel::bandSpacingHz && channels > 16)
            channels /= 2;
        decimation = channels / PlateModel::oversampling;
        spacingHz = sampleRate / channels;

        // Prototype low-pass: flat to half a band (where the modes are), stopping from 3.5 bands
        // (what folds back onto the flat part at the band rate comes from there)
        const double passHz = 0.5 * spacingHz, stopHz = (PlateModel::oversampling - 0.5) * spacingHz;
        const double transition = 2.0 * pi * (stopHz - passHz) / sampleRate;
        const double a = PlateModel::stopbandDb;
        taps = ((int) std::ceil ((a - 8.0) / (2.285 * transition))) | 1;
        const double beta = 0.1102 * (a - 8.7);
        const double cutoff = 0.5 * (passHz + stopHz) / sampleRate;     // cycles per sample
        double sum = 0.0;
        std::vector<double> h ((size_t) taps);
        for (int i = 0; i < taps; ++i)
        {
            const double n = i - 0.5 * (taps - 1);
            const double x = 2.0 * pi * cutoff * n;
            const double sinc = 2 * i == taps - 1 ? 2.0 * cutoff : 2.0 * cutoff * std::sin (x) / x;
            const double r = 2.0 * i / (taps - 1) - 1.0;
            h[(size_t) i] = sinc * besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / besselI0 (beta);
            sum += h[(size_t) i];
        }
        analysis.resize ((size_t) taps);
        synthesis.resize ((size_t) taps);
        for (int i = 0; i < taps; ++i)
        {
            analysis[(size_t) i] = (float) (h[(size_t) i] / sum);
            synthesis[(size_t) i] = (float) (2.0 * decimation * h[(size_t) i] / sum);     // twice: the real part of one side
        }

        int size = 1;
        while (size < taps + 1)
            size *= 2;
        history.assign ((size_t) size, 0.0f);
        historyMask = size - 1;
        size = 1;
        while (size < taps + decimation + 1)
            size *= 2;
        overlapLeft.assign ((size_t) size, 0.0f);
        overlapRight.assign ((size_t) size, 0.0f);
        overlapMask = size - 1;

        // e^{j 2 pi t / K}, and the FFT's bit reversal
        twiddleRe.resize ((size_t) channels);
        twiddleIm.resize ((size_t) channels);
        for (int t = 0; t < channels; ++t)
        {
            twiddleRe[(size_t) t] = (float) std::cos (2.0 * pi * t / channels);
            twiddleIm[(size_t) t] = (float) std::sin (2.0 * pi * t / channels);
        }
        bitReverse.resize ((size_t) channels);
        int bits = 0;
        while ((1 << bits) < channels)
            ++bits;
        for (int i = 0; i < channels; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                r |= ((i >> b) & 1) << (bits - 1 - b);
            bitReverse[(size_t) i] = r;
        }
        fftRe.assign ((size_t) channels, 0.0f);
        fftIm.assign ((size_t) channels, 0.0f);
        for (auto* v : { &leftRe, &leftIm, &rightRe, &rightIm })
            v->assign ((size_t) channels, 0.0f);
    }

    /** The plate's modes below 20 kHz (or 0.45 of the rate), sorted, each in its band. */
    void buildModes()
    {
        using namespace PlateModel;
        const double rigidity = youngsModulus * std::pow (thicknessMetres, 3.0) / (12.0 * (1.0 - poissonRatio * poissonRatio));
        const double massPerArea = density * thicknessMetres;
        const double kappaSquared = rigidity / massPerArea;          // (m^2/s)^2
        const double cSquared = tensionNewtonsPerMetre / massPerArea;
        const double top = std::min (highestHz, 0.45 * sampleRate);

        struct Mode { double hz, driver, left, right; };
        std::vector<Mode> modes;
        modes.reserve (30000);

        uint32_t seed = 0x1234567u;
        const auto random = [&seed]
        {
            seed = seed * 1664525u + 1013904223u;
            return (double) (seed >> 8) / 16777216.0;     // 0 .. 1
        };

        const auto hz = [&] (double betaSquared)
        {
            return std::sqrt (kappaSquared * betaSquared * betaSquared + cSquared * betaSquared) / (2.0 * pi);
        };

        for (int m = 1;; ++m)
        {
            const double kx = m * pi / lengthMetres;
            if (hz (kx * kx) > top + 1.0)
                break;
            for (int n = 1;; ++n)
            {
                const double ky = n * pi / widthMetres;
                const double f = hz (kx * kx + ky * ky) + jitterHz * (2.0 * random() - 1.0);
                if (f > top + 1.0)
                    break;
                if (f < lowestHz || f > top)
                    continue;
                const auto shape = [m, n] (double x, double y)
                {
                    const double v = std::sin (m * pi * x) * std::sin (n * pi * y);
                    return std::copysign (std::pow (std::abs (v), shapePower), v);
                };
                modes.push_back ({ f, shape (driverX, driverY), shape (leftX, leftY), shape (rightX, rightY) });
            }
        }
        std::sort (modes.begin(), modes.end(), [] (const Mode& a, const Mode& b) { return a.hz < b.hz; });

        // Each mode's input gain is its shape at the driver, and its outputs its shape at the
        // pickups. The impulse response of a mode, A cos(w t) e^{-s t}, is its complex one-pole's
        // response times two (the real part is taken at the end); at the band rate the pole's
        // gain is the decimation times A / 2. Its response is a value a sample, so A is over the
        // rate too, for the same level at every rate: outputLevel is as at 48 kHz.
        double sum = 0.0;
        for (const auto& mode : modes)
            sum += mode.driver * mode.driver * 0.5 * (mode.left * mode.left + mode.right * mode.right);
        const double norm = outputLevel * 48000.0 / sampleRate / std::sqrt (std::max (sum, 1e-9));

        bands.clear();
        modeHz.clear(); modeCos.clear(); modeSin.clear(); input.clear(); outLeft.clear(); outRight.clear();
        for (size_t i = 0; i < modes.size();)
        {
            Band band;
            band.k = (int) std::lround (modes[i].hz / spacingHz);
            band.begin = modeHz.size();
            for (; i < modes.size() && (int) std::lround (modes[i].hz / spacingHz) == band.k; ++i)
            {
                const auto& mode = modes[i];
                const double angle = 2.0 * pi * (mode.hz - band.k * spacingHz) * decimation / sampleRate;
                float c = (float) std::cos (angle), s = (float) std::sin (angle);
                // On the unit circle or just inside, never outside: frozen, a pole a hair over 1 would grow
                while ((double) c * c + (double) s * s > 1.0)
                {
                    c = std::nextafter (c, 0.0f);
                    s = std::nextafter (s, 0.0f);
                }
                modeHz.push_back ((float) mode.hz);
                modeCos.push_back (c);
                modeSin.push_back (s);
                input.push_back ((float) (0.5 * decimation * mode.driver));
                outLeft.push_back ((float) (norm * mode.left));
                outRight.push_back ((float) (norm * mode.right));
            }
            // Pad to a multiple of the lanes with silent modes, so the loop has no remainder
            while ((modeHz.size() - band.begin) % lanes != 0)
            {
                modeHz.push_back (0.0f); modeCos.push_back (0.0f); modeSin.push_back (0.0f);
                input.push_back (0.0f); outLeft.push_back (0.0f); outRight.push_back (0.0f);
            }
            band.end = modeHz.size();
            bands.push_back (band);
        }

        const size_t count = modeHz.size();
        poleRe.assign (count, 0.0f);
        poleIm.assign (count, 0.0f);
        stateRe.assign (count, 0.0f);
        stateIm.assign (count, 0.0f);
        holdFrames = std::max (1, (int) std::lround (0.05 * sampleRate / decimation));
        polesSet = false;
    }

    /** Each mode's pole from its decay rate: the controls' three bands, weighted as Modern's
        one-pole split weights them, plus the plate's own loss. */
    void setPoles() noexcept
    {
        const double perStep = std::log (1000.0) * decimation / sampleRate;     // 60 dB in RT60 seconds
        for (size_t i = 0; i < modeHz.size(); ++i)
        {
            const double f = modeHz[i];
            const double x = (f / lowCrossoverHz) * (f / lowCrossoverHz);
            const double y = (f / highCrossoverHz) * (f / highCrossoverHz);
            const double low = 1.0 / (1.0 + x), high = y / (1.0 + y), mid = 1.0 - low - high;
            const double own = PlateModel::ownLossPerHz * std::max (0.0, f - PlateModel::ownLossFromHz);
            const double perSecond = low * rate[0] + mid * rate[1] + high * rate[2] + own * rate[3];
            const float r = perSecond > 0.0 ? (float) std::exp (-perSecond * perStep) : 1.0f;
            poleRe[i] = r * modeCos[i];
            poleIm[i] = r * modeSin[i];
        }
        polesSet = true;
    }

    //==============================================================================
    /** In-place FFT with e^{+j}: X[k] = sum x[r] e^{j 2 pi k r / K}. */
    void fft (float* re, float* im) const noexcept
    {
        for (int i = 0; i < channels; ++i)
        {
            const int j = bitReverse[(size_t) i];
            if (j > i)
            {
                std::swap (re[i], re[j]);
                std::swap (im[i], im[j]);
            }
        }
        for (int size = 2; size <= channels; size *= 2)
        {
            const int half = size / 2, stride = channels / size;
            for (int start = 0; start < channels; start += size)
                for (int j = 0; j < half; ++j)
                {
                    const float wr = twiddleRe[(size_t) (j * stride)], wi = twiddleIm[(size_t) (j * stride)];
                    const int a = start + j, b = a + half;
                    const float tr = wr * re[b] - wi * im[b], ti = wr * im[b] + wi * re[b];
                    re[b] = re[a] - tr; im[b] = im[a] - ti;
                    re[a] += tr; im[a] += ti;
                }
        }
    }

    /** Every `decimation` samples: analysis, the modes, synthesis. */
    void frame() noexcept
    {
        // Analysis: x_k = sum_i h[i] x[n-i] e^{-j w_k (n-i)}, folded into one FFT
        std::fill (fftRe.begin(), fftRe.end(), 0.0f);
        std::fill (fftIm.begin(), fftIm.end(), 0.0f);
        const int newest = historyIndex - 1;
        for (int i = 0; i < taps; ++i)
            fftRe[(size_t) (i & (channels - 1))] += analysis[(size_t) i] * history[(size_t) ((newest - i) & historyMask)];
        fft (fftRe.data(), fftIm.data());

        const bool renormalize = holding && ++holdCount >= holdFrames;
        if (renormalize)
            holdCount = 0;

        float* __restrict sr = stateRe.data();
        float* __restrict si = stateIm.data();
        const float* __restrict ar = poleRe.data();
        const float* __restrict ai = poleIm.data();
        const float* __restrict b = input.data();
        const float* __restrict cl = outLeft.data();
        const float* __restrict cr = outRight.data();

        for (auto* v : { &leftRe, &leftIm, &rightRe, &rightIm })
            std::fill (v->begin(), v->end(), 0.0f);

        for (auto& band : bands)
        {
            const int k = band.k;
            // The band's input, moved to baseband on the input's time axis
            const int t = (channels - (k * frameTime) % channels) % channels;
            const float xr = fftRe[(size_t) k] * twiddleRe[(size_t) t] - fftIm[(size_t) k] * twiddleIm[(size_t) t];
            const float xi = fftRe[(size_t) k] * twiddleIm[(size_t) t] + fftIm[(size_t) k] * twiddleRe[(size_t) t];

            float yl = 0.0f, ylI = 0.0f, yr = 0.0f, yrI = 0.0f;
            {
                // The sums may be taken in any order, so the loop runs four or eight modes at a
                // time (the order is fixed for a build, so the result is the same on every run)
               #if defined (__clang__)
                #pragma clang fp reassociate (on)
               #endif
                for (size_t m = band.begin; m < band.end; ++m)
                {
                    const float re = ar[m] * sr[m] - ai[m] * si[m] + b[m] * xr;
                    const float im = ar[m] * si[m] + ai[m] * sr[m] + b[m] * xi;
                    sr[m] = re;
                    si[m] = im;
                    yl += cl[m] * re; ylI += cl[m] * im;
                    yr += cr[m] * re; yrI += cr[m] * im;
                }
            }

            if (renormalize)
                hold (band);

            // Back up from baseband on the input's time axis: e^{j w_k (n - delay)}
            const int u = (int) (((int64_t) k * (frameTime - (taps - 1)) % channels + channels) % channels);
            const float wr = twiddleRe[(size_t) u], wi = twiddleIm[(size_t) u];
            leftRe[(size_t) k] = yl * wr - ylI * wi;
            leftIm[(size_t) k] = yl * wi + ylI * wr;
            rightRe[(size_t) k] = yr * wr - yrI * wi;
            rightIm[(size_t) k] = yr * wi + yrI * wr;
        }
        if (renormalize)
            holdValid = true;

        fft (leftRe.data(), leftIm.data());
        fft (rightRe.data(), rightIm.data());

        // Synthesis: twice the real part, through the prototype, overlap-added
        for (int i = 0; i < taps; ++i)
        {
            const size_t r = (size_t) (i & (channels - 1));
            const size_t at = (size_t) ((overlapIndex + i) & overlapMask);
            overlapLeft[at] += synthesis[(size_t) i] * leftRe[r];
            overlapRight[at] += synthesis[(size_t) i] * rightRe[r];
        }

        frameTime = (frameTime + decimation) % channels;
    }

    /** Frozen: rescales the band to the energy it had when the hold began (a float pole can't
        be exactly lossless, and rounding would slowly move the level). */
    void hold (Band& band) noexcept
    {
        double energy = 0.0;
        for (size_t m = band.begin; m < band.end; ++m)
            energy += (double) stateRe[m] * stateRe[m] + (double) stateIm[m] * stateIm[m];

        if (! holdValid)
        {
            band.holdEnergy = (float) energy;
            return;
        }
        if (energy <= 0.0 || band.holdEnergy <= 0.0f)
            return;
        const float g = (float) std::sqrt ((double) band.holdEnergy / energy);
        for (size_t m = band.begin; m < band.end; ++m)
        {
            stateRe[m] *= g;
            stateIm[m] *= g;
        }
    }

    /** Exact equality, which the glides rely on to land on their targets. */
    static bool equal (double a, double b) noexcept    { return ! (a < b || a > b); }

    bool settled() const noexcept
    {
        for (size_t i = 0; i < rate.size(); ++i)
            if (! equal (rate[i], targetRate[i]))
                return false;
        return true;
    }

    static double besselI0 (double x) noexcept
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 50; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
            if (term < 1e-12 * sum)
                break;
        }
        return sum;
    }

    static constexpr double pi = 3.14159265358979323846;
    static constexpr double lowCrossoverHz = 200.0, highCrossoverHz = 4000.0;     // as Modern's split
    static constexpr size_t lanes = 8;

    double sampleRate = 48000.0, spacingHz = 750.0;
    int channels = 64, decimation = 16, taps = 1;
    std::vector<float> analysis, synthesis;
    std::vector<float> history, overlapLeft, overlapRight;
    int historyMask = 0, overlapMask = 0, historyIndex = 0, overlapIndex = 0, phase = 0, frameTime = 0;
    std::vector<float> twiddleRe, twiddleIm, fftRe, fftIm, leftRe, leftIm, rightRe, rightIm;
    std::vector<int> bitReverse;

    std::vector<Band> bands;
    std::vector<float> modeHz, modeCos, modeSin, input, outLeft, outRight;
    std::vector<float> poleRe, poleIm, stateRe, stateIm;

    std::array<double, 4> rate {}, targetRate {};
    bool holding = false, holdValid = false, polesSet = false;
    int holdFrames = 1, holdCount = 0;
};
} // namespace ReverbDsp
