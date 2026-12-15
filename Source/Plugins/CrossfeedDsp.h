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

// The Headphone Crossfeed's processing, with no JUCE, so the tests build it on its own.
//
// Each ear gets its own channel through the same-ear path D and the other channel through the
// opposite-ear path C:
//
//   left out  = D(left)  + C(right)
//   right out = D(right) + C(left)
//
// Classic (the only model so far) is a Bauer-style crossfeed with a stronger bass blend than the usual
// settings:
//
//   C: a minimum-phase low-pass, -6.75 dB in the bass, -16 dB at 1 kHz, -31 dB at 4 kHz, getting steeper
//      toward 8 kHz (standing in for the head's shadow, much stronger than a real head's), then a
//      94 us delay;
//   D: flat above about 4 kHz, with a -5 dB bass shelf to offset the bass the two paths add up to in
//      phase, and +0.5 dB around 1 kHz to offset their partial cancellation there, so a centered sound
//      comes out flat (D + C within +-0.6 dB).
//
// Both are analog prototypes, turned into biquads by the bilinear transform at whatever rate it runs;
// below 88.2 kHz, D also has a gentle roll-off at the very top of the band (see Classic::bandEdgeB).
// tests/crossfeed-dsp checks Classic's response up to Nyquist. The delay is a third-order Lagrange
// interpolator; it sits on C, which is -45 dB above 8 kHz, where its error would be.
//
// Amount blends the whole crossfeed in: out = in + a (D(in) - in + C(other)), so 0% passes the input
// through bit for bit, 100% is the full crossfeed, and the mono sum stays flat at every setting. Presets
// made before this was fixed, with Amount below 100%, keep the old curve (setLegacyAmount): there Amount
// scales only C, and D's bass shelf stays.
//
// Sample-rate independent, no latency, no allocation, double precision inside.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace CrossfeedDsp
{
constexpr double pi = 3.14159265358979323846;

/** How long the output rings after the input stops, to -120 dB, with margin. */
constexpr double tailSeconds = 0.01;

/** Amount glides to a new value over this long. */
constexpr double amountGlideSeconds = 0.05;

//==============================================================================
// Classic's analog prototypes. Each section is a zero pair (or a real zero) over a pole pair (or a real
// pole), normalized to 1 at DC; the path's gain is its DC gain. Frequencies in Hz.

struct FirstOrder { double zeroHz, poleHz; };
struct SecondOrder { double zeroHz, zeroQ, poleHz, poleQ; };

namespace Classic
{
    constexpr double directGain = 0.560035420439;
    constexpr std::array<SecondOrder, 3> directSections { {
        { 574.7534618, 0.7493588601, 597.9582832, 0.8264453993 },
        { 172.946931,  0.5306589866, 225.7949654, 0.501 },
        { 2928.308051, 1.339674089,  2892.257321, 1.344444074 },
    } };

    // Below 88.2 kHz, Classic's same-ear path rolls off at the very top of the band: -4 dB just below
    // Nyquist, -2 to -4 degrees at 20 kHz. One digital biquad, defined relative to Nyquist. Inaudible,
    // but part of Classic's response at these rates.
    constexpr double bandEdgeBelowRate = 88200.0;
    constexpr double bandEdgeB[3] = { 0.99067602638, 1.83610161669, 0.851590239666 };
    constexpr double bandEdgeA[3] = { 1.0, 1.83422948964, 0.844138393098 };

    constexpr double crossGain = 0.459233455971;
    constexpr std::array<FirstOrder, 2> crossFirstOrder { {
        { 215.5984916, 6469.246563 },
        { 1903.89579,  244.6636954 },
    } };
    constexpr std::array<SecondOrder, 3> crossSections { {
        { 20000.0,     0.501,        4679.522383, 1.545027024 },
        { 2030.151782, 1.234456094,  531.4381124, 0.6326214648 },
        { 5835.107964, 1.337878008,  2158.020194, 1.897830076 },
    } };
    constexpr double crossDelaySeconds = 94.06941474e-6;
}

//==============================================================================
/** A biquad (or first-order section, with b2 = a2 = 0), transposed direct form II, in double. */
struct Section
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double z1 = 0.0, z2 = 0.0;

    double process (double x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void reset() noexcept { z1 = z2 = 0.0; }

    void flushTiny() noexcept
    {
        if (std::abs (z1) < 1.0e-30) z1 = 0.0;
        if (std::abs (z2) < 1.0e-30) z2 = 0.0;
    }

    /** (1 + s/wz) / (1 + s/wp), bilinear-transformed with K = 2 fs. */
    static Section firstOrder (const FirstOrder& p, double sampleRate) noexcept
    {
        const double k = 2.0 * sampleRate;
        const double wz = 2.0 * pi * p.zeroHz, wp = 2.0 * pi * p.poleHz;
        const double a0 = 1.0 + k / wp;
        Section s;
        s.b0 = (1.0 + k / wz) / a0;
        s.b1 = (1.0 - k / wz) / a0;
        s.a1 = (1.0 - k / wp) / a0;
        return s;
    }

    /** (s²/wz² + s/(wz Qz) + 1) / (s²/wp² + s/(wp Qp) + 1), bilinear-transformed with K = 2 fs. */
    static Section secondOrder (const SecondOrder& p, double sampleRate) noexcept
    {
        const double k = 2.0 * sampleRate;
        const auto coefficients = [k] (double hz, double q, double& c0, double& c1, double& c2)
        {
            const double w = 2.0 * pi * hz, kk = k * k / (w * w), kq = k / (w * q);
            c0 = kk + kq + 1.0;
            c1 = 2.0 - 2.0 * kk;
            c2 = kk - kq + 1.0;
        };
        double n0, n1, n2, d0, d1, d2;
        coefficients (p.zeroHz, p.zeroQ, n0, n1, n2);
        coefficients (p.poleHz, p.poleQ, d0, d1, d2);
        Section s;
        s.b0 = n0 / d0; s.b1 = n1 / d0; s.b2 = n2 / d0;
        s.a1 = d1 / d0; s.a2 = d2 / d0;
        return s;
    }
};

/** A path's sections in series. */
class Path
{
public:
    static constexpr int maxSections = 6;

    void clear() noexcept { count = 0; }

    void add (const Section& s) noexcept
    {
        if (count < maxSections)
            sections[(size_t) count++] = s;
    }

    /** Scales the path's gain (on the first section). */
    void scale (double gain) noexcept
    {
        if (count == 0)
            add (Section {});
        sections[0].b0 *= gain; sections[0].b1 *= gain; sections[0].b2 *= gain;
    }

    double process (double x) noexcept
    {
        for (int i = 0; i < count; ++i)
            x = sections[(size_t) i].process (x);
        return x;
    }

    void reset() noexcept
    {
        for (auto& s : sections)
            s.reset();
    }

    void flushTiny() noexcept
    {
        for (int i = 0; i < count; ++i)
            sections[(size_t) i].flushTiny();
    }

private:
    std::array<Section, maxSections> sections {};
    int count = 0;
};

//==============================================================================
/** A fractional delay: third-order Lagrange interpolation, with the fraction kept between 1 and 2
    samples, where it's flattest. */
class FractionalDelay
{
public:
    static constexpr int size = 256;   // a power of two, longer than the delay at 2 MHz

    void setDelay (double samples) noexcept
    {
        samples = std::clamp (samples, 0.0, (double) (size - 8));
        base = std::max (0, (int) std::floor (samples) - 1);
        const double d = samples - base;

        for (int k = 0; k < 4; ++k)
        {
            double h = 1.0;
            for (int j = 0; j < 4; ++j)
                if (j != k)
                    h *= (d - j) / (double) (k - j);
            taps[(size_t) k] = h;
        }
    }

    double process (double x) noexcept
    {
        buffer[(size_t) write] = x;
        double y = 0.0;
        for (int k = 0; k < 4; ++k)
            y += taps[(size_t) k] * buffer[(size_t) ((write - base - k) & (size - 1))];
        write = (write + 1) & (size - 1);
        return y;
    }

    void reset() noexcept
    {
        buffer.fill (0.0);
        write = 0;
    }

    void flushTiny() noexcept
    {
        for (auto& v : buffer)
            if (std::abs (v) < 1.0e-30)
                v = 0.0;
    }

private:
    std::array<double, size> buffer {};
    std::array<double, 4> taps { 1.0, 0.0, 0.0, 0.0 };
    int base = 0, write = 0;
};

//==============================================================================
/** The stereo crossfeed. prepare() before process(); process() works in place. */
class Crossfeed
{
public:
    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;

        for (int ch = 0; ch < 2; ++ch)
        {
            auto& d = direct[(size_t) ch];
            d.clear();
            for (const auto& s : Classic::directSections)
                d.add (Section::secondOrder (s, rate));
            if (rate < Classic::bandEdgeBelowRate)
            {
                Section edge;
                edge.b0 = Classic::bandEdgeB[0]; edge.b1 = Classic::bandEdgeB[1]; edge.b2 = Classic::bandEdgeB[2];
                edge.a1 = Classic::bandEdgeA[1]; edge.a2 = Classic::bandEdgeA[2];
                d.add (edge);
            }
            d.scale (Classic::directGain);

            auto& c = cross[(size_t) ch];
            c.clear();
            for (const auto& s : Classic::crossFirstOrder)
                c.add (Section::firstOrder (s, rate));
            for (const auto& s : Classic::crossSections)
                c.add (Section::secondOrder (s, rate));
            c.scale (Classic::crossGain);

            delay[(size_t) ch].setDelay (Classic::crossDelaySeconds * rate);
        }

        glideSamples = std::max (1, (int) std::lround (amountGlideSeconds * rate));
        setAmountImmediately (target);
        reset();
    }

    /** Clears what it's still playing. */
    void reset() noexcept
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            direct[(size_t) ch].reset();
            cross[(size_t) ch].reset();
            delay[(size_t) ch].reset();
        }
    }

    /** 0..1; glides there over amountGlideSeconds. */
    void setAmount (double newAmount) noexcept
    {
        newAmount = std::clamp (newAmount, 0.0, 1.0);
        if (newAmount < target || newAmount > target)
        {
            target = newAmount;
            step = (target - amount) / glideSamples;
            remaining = glideSamples;
        }
    }

    void setAmountImmediately (double newAmount) noexcept
    {
        target = amount = std::clamp (newAmount, 0.0, 1.0);
        remaining = 0;
    }

    double getAmount() const noexcept { return amount; }

    /** The curve before the fix: Amount scales only C, and D's bass shelf stays at every setting. */
    void setLegacyAmount (bool legacy) noexcept { legacyAmount = legacy; }

    void process (float* left, float* right, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            if (remaining > 0)
                amount = --remaining == 0 ? target : amount + step;

            const double l = left[i], r = right[i];
            const double dl = direct[0].process (l), dr = direct[1].process (r);
            const double cl = delay[0].process (cross[0].process (l));
            const double cr = delay[1].process (cross[1].process (r));

            if (legacyAmount)
            {
                left[i]  = (float) (dl + amount * cr);
                right[i] = (float) (dr + amount * cl);
            }
            else
            {
                left[i]  = (float) (l + amount * (dl - l + cr));
                right[i] = (float) (r + amount * (dr - r + cl));
            }
        }

        // An IIR's state decays toward zero forever: stop it at the bottom of double's range
        for (int ch = 0; ch < 2; ++ch)
        {
            direct[(size_t) ch].flushTiny();
            cross[(size_t) ch].flushTiny();
            delay[(size_t) ch].flushTiny();
        }
    }

private:
    double rate = 48000.0;
    std::array<Path, 2> direct, cross;
    std::array<FractionalDelay, 2> delay;

    double amount = 1.0, target = 1.0, step = 0.0;
    int remaining = 0, glideSamples = 2400;
    bool legacyAmount = false;
};

} // namespace CrossfeedDsp
