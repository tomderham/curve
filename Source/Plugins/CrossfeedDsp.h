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
// Classic is a Bauer-style crossfeed with a stronger bass blend than the usual settings:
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
// Natural starts from the ratio between the ears, R = C / D, for speakers at an angle: the delay
// between the ears of a head (larger than Classic's in the treble, and set by the angle), with a level
// difference that's 0 dB in the bass, as a real head's is, and grows faster than a real head's above
// a few hundred hertz. Then D = 1 / (1 + R) and C = R / (1 + R): a centered sound comes out exactly
// as it went in, whatever R is. A real head's level difference grows too slowly for that: a sound on
// one side would get +7 dB around 1.4 kHz, where the two paths would cancel for a centered one; here
// it's +1.3 dB at most, at every angle. It runs as a loop, y = own + R(other) - R(y).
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
#include <vector>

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

    /** What process (x) would give, without moving on. */
    double peek (double x) const noexcept { return b0 * x + z1; }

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

    /** What process (x) would give, without moving on. */
    double peek (double x) const noexcept
    {
        for (int i = 0; i < count; ++i)
            x = sections[(size_t) i].peek (x);
        return x;
    }

    /** How much of this sample's input reaches this sample's output. */
    double instantGain() const noexcept
    {
        double g = 1.0;
        for (int i = 0; i < count; ++i)
            g *= sections[(size_t) i].b0;
        return g;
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

    /** The output for this sample, without its own input (see currentTap). */
    double peekPast() const noexcept
    {
        double y = 0.0;
        for (int k = 0; k < 4; ++k)
            if (base + k > 0)
                y += taps[(size_t) k] * buffer[(size_t) ((write - base - k) & (size - 1))];
        return y;
    }

    /** How much of this sample's input is in this sample's output: under two samples' delay, some. */
    double currentTap() const noexcept { return base == 0 ? taps[0] : 0.0; }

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
/** The models. */
enum class Model { classic, natural };

/** What the crossfeed does, apart from Amount. Angle is Natural's: where the speakers are, either
    side of center, in degrees. */
struct Settings
{
    Model model = Model::classic;
    double angleDegrees = 30.0;

    bool operator== (const Settings& o) const noexcept
    {
        return model == o.model && (model == Model::classic || std::abs (angleDegrees - o.angleDegrees) < 1.0e-9);
    }
    bool operator!= (const Settings& o) const noexcept { return ! (*this == o); }
};

constexpr double minAngleDegrees = 15.0, maxAngleDegrees = 60.0;

/** Natural's figures. The opposite-ear path is the same-ear one through R, the ratio between the
    ears: a low-pass shelf (two equal first-order sections, falling to -highIld at the top) and then a
    delay, together arriving as late as a head's low-frequency delay for the angle (3 a/c sin(angle),
    a spherical head of radius a). The angle scales R's frequencies with that delay, so at every
    angle the ears are as far apart in level where the two paths would comb. */
namespace Natural
{
    constexpr double headRadius = 0.0875;            // m
    constexpr double speedOfSound = 343.0;           // m/s
    constexpr double highIldDb = 22.0;               // R's level at the top
    constexpr double cornerHz = 800.0;               // R's poles, at 30 degrees

    // For a source anywhere, by the sine of its angle off center (0 ahead, 1 at one side); the
    // crossfeed's own, below, are for its range of angles.

    /** The low-frequency delay between the ears, in seconds. */
    inline double lateralDelay (double sine) noexcept { return 3.0 * headRadius / speedOfSound * sine; }

    /** R's shelf, one of the two sections: the pole and the zero, in Hz. sine > 0. */
    inline FirstOrder lateralShelf (double sine) noexcept
    {
        const double pole = cornerHz * 0.5 / sine;
        return { pole * std::pow (10.0, highIldDb / 40.0), pole };
    }

    /** R's delay: the head's delay less what the shelf already delays the bass by. sine > 0. */
    inline double lateralDelaySeconds (double sine) noexcept
    {
        const auto s = lateralShelf (sine);
        const double shelfDelay = 2.0 * (1.0 / (2.0 * pi * s.poleHz) - 1.0 / (2.0 * pi * s.zeroHz));
        return std::max (0.0, lateralDelay (sine) - shelfDelay);
    }

    inline double angleSine (double angleDegrees) noexcept
    {
        return std::sin (std::clamp (angleDegrees, minAngleDegrees, maxAngleDegrees) * pi / 180.0);
    }

    /** The low-frequency delay between the ears for a source at this angle, in seconds. */
    inline double interauralDelay (double angleDegrees) noexcept { return lateralDelay (angleSine (angleDegrees)); }

    /** R's shelf at this angle. */
    inline FirstOrder shelf (double angleDegrees) noexcept { return lateralShelf (angleSine (angleDegrees)); }

    /** R's delay at this angle. */
    inline double delaySeconds (double angleDegrees) noexcept { return lateralDelaySeconds (angleSine (angleDegrees)); }
}

//==============================================================================
/** One model at one setting, at full amount, for both channels. For each channel it gives the part
    from its own side and the part from the other (Natural can't tell them apart, so its "own" is the
    whole and its "other" 0). */
class Engine
{
public:
    void configure (const Settings& newSettings, double sampleRate) noexcept
    {
        settings = newSettings;
        rate = sampleRate;

        for (int ch = 0; ch < 2; ++ch)
        {
            auto& d = direct[(size_t) ch];
            auto& c = cross[(size_t) ch];
            d.clear();
            c.clear();

            if (settings.model == Model::classic)
            {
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

                for (const auto& s : Classic::crossFirstOrder)
                    c.add (Section::firstOrder (s, rate));
                for (const auto& s : Classic::crossSections)
                    c.add (Section::secondOrder (s, rate));
                c.scale (Classic::crossGain);

                delay[(size_t) ch].setDelay (Classic::crossDelaySeconds * rate);
            }
            else
            {
                // Natural: c is R on the other side's input, d is R in the feedback loop
                const auto shelf = Section::firstOrder (Natural::shelf (settings.angleDegrees), rate);
                for (auto* p : { &c, &d })
                {
                    p->add (shelf);
                    p->add (shelf);
                }
                const double samples = Natural::delaySeconds (settings.angleDegrees) * rate;
                delay[(size_t) ch].setDelay (samples);
                loopDelay[(size_t) ch].setDelay (samples);
            }
        }

        reset();
    }

    const Settings& getSettings() const noexcept { return settings; }

    void reset() noexcept
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            direct[(size_t) ch].reset();
            cross[(size_t) ch].reset();
            delay[(size_t) ch].reset();
            loopDelay[(size_t) ch].reset();
        }
    }

    /** own[ch] and other[ch] for the input pair. */
    void process (double l, double r, double (&own)[2], double (&other)[2]) noexcept
    {
        if (settings.model == Model::classic)
        {
            own[0] = direct[0].process (l);
            own[1] = direct[1].process (r);
            other[0] = delay[1].process (cross[1].process (r));
            other[1] = delay[0].process (cross[0].process (l));
            return;
        }

        // Natural: y = (own + R other) / (1 + R), as y = s - R(y). R's delay may be under two samples,
        // so the loop's output can depend on itself in the same sample: solved for y directly.
        const double in[2] = { l, r };
        for (int ch = 0; ch < 2; ++ch)
        {
            const double s = in[ch] + cross[(size_t) ch].process (delay[(size_t) ch].process (in[1 - ch]));

            auto& loop = loopDelay[(size_t) ch];
            auto& path = direct[(size_t) ch];
            const double rest = path.peek (loop.peekPast());
            const double gain = loop.currentTap() * path.instantGain();
            const double y = (s - rest) / (1.0 + gain);

            path.process (loop.process (y));
            own[ch] = y;
            other[ch] = 0.0;
        }
    }

    void flushTiny() noexcept
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            direct[(size_t) ch].flushTiny();
            cross[(size_t) ch].flushTiny();
            delay[(size_t) ch].flushTiny();
            loopDelay[(size_t) ch].flushTiny();
        }
    }

private:
    Settings settings;
    double rate = 48000.0;
    std::array<Path, 2> direct, cross;   // Classic: D and C; Natural: R in the loop and R on the input
    std::array<FractionalDelay, 2> delay, loopDelay;
};

//==============================================================================
/** The stereo crossfeed. prepare() before process(); process() works in place. A change of model or
    angle crossfades from the old setting to the new over changeSeconds. */
class Crossfeed
{
public:
    static constexpr double changeSeconds = 0.05;

    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        glideSamples = std::max (1, (int) std::lround (amountGlideSeconds * rate));
        changeSamples = std::max (1, (int) std::lround (changeSeconds * rate));
        setSettingsImmediately (target);
        setAmountImmediately (targetAmount);
        reset();
    }

    /** Clears what it's still playing. */
    void reset() noexcept
    {
        engines[0].reset();
        engines[1].reset();
    }

    /** The model and angle: crossfades to them (after any crossfade under way). */
    void setSettings (const Settings& s) noexcept { target = s; }

    void setSettingsImmediately (const Settings& s) noexcept
    {
        target = s;
        current = 0;
        fade = 0;
        engines[0].configure (s, rate);
    }

    const Settings& getSettings() const noexcept { return engines[(size_t) current].getSettings(); }

    /** 0..1; glides there over amountGlideSeconds. */
    void setAmount (double newAmount) noexcept
    {
        newAmount = std::clamp (newAmount, 0.0, 1.0);
        if (newAmount < targetAmount || newAmount > targetAmount)
        {
            targetAmount = newAmount;
            step = (targetAmount - amount) / glideSamples;
            remaining = glideSamples;
        }
    }

    void setAmountImmediately (double newAmount) noexcept
    {
        targetAmount = amount = std::clamp (newAmount, 0.0, 1.0);
        remaining = 0;
    }

    double getAmount() const noexcept { return amount; }

    /** The curve before the fix: Amount scales only C, and D's bass shelf stays at every setting.
        Classic's only (presets from then are all Classic); Natural always blends the whole. */
    void setLegacyAmount (bool legacy) noexcept { legacyAmount = legacy; }

    void process (float* left, float* right, int numSamples) noexcept
    {
        // A NaN or infinity let in would stay in the filters for good: silence instead
        for (int n = 0; n < numSamples; ++n)
        {
            if (! std::isfinite (left[n]))
                left[n] = 0.0f;
            if (! std::isfinite (right[n]))
                right[n] = 0.0f;
        }

        for (int i = 0; i < numSamples; ++i)
        {
            if (fade == 0 && target != engines[(size_t) current].getSettings())
            {
                engines[(size_t) (1 - current)].configure (target, rate);
                fade = changeSamples;
            }

            if (remaining > 0)
                amount = --remaining == 0 ? targetAmount : amount + step;

            const double l = left[i], r = right[i];
            double out[2];
            mix (engines[(size_t) current], l, r, out);

            if (fade > 0)
            {
                double next[2];
                mix (engines[(size_t) (1 - current)], l, r, next);
                const double x = 1.0 - (double) --fade / (double) changeSamples;
                out[0] += x * (next[0] - out[0]);
                out[1] += x * (next[1] - out[1]);
                if (fade == 0)
                    current = 1 - current;
            }

            left[i] = (float) out[0];
            right[i] = (float) out[1];
        }

        // An IIR's state decays toward zero forever: stop it at the bottom of double's range
        engines[0].flushTiny();
        engines[1].flushTiny();
    }

private:
    /** One engine's output at the Amount now. */
    void mix (Engine& engine, double l, double r, double (&out)[2]) noexcept
    {
        double own[2], other[2];
        engine.process (l, r, own, other);

        if (legacyAmount && engine.getSettings().model == Model::classic)
        {
            out[0] = own[0] + amount * other[0];
            out[1] = own[1] + amount * other[1];
        }
        else
        {
            out[0] = l + amount * (own[0] - l + other[0]);
            out[1] = r + amount * (own[1] - r + other[1]);
        }
    }

    double rate = 48000.0;
    std::array<Engine, 2> engines;
    int current = 0, fade = 0, changeSamples = 2400;
    Settings target;

    double amount = 1.0, targetAmount = 1.0, step = 0.0;
    int remaining = 0, glideSamples = 2400;
    bool legacyAmount = false;
};


//==============================================================================
/** What each ear gets of one side's sound, in dB, at frequencies evenly spaced on a log scale (each in
    the middle of its share) from lowHz to highHz, for the window's picture. */
struct Response
{
    std::vector<float> sameEar, oppositeEar;
};

inline Response previewResponse (const Settings& settings, double amount, bool legacyAmount, double lowHz, double highHz, int points)
{
    constexpr double rate = 48000.0;
    constexpr int length = 8192;
    Crossfeed crossfeed;
    crossfeed.setLegacyAmount (legacyAmount);
    crossfeed.setSettingsImmediately (settings);
    crossfeed.prepare (rate);
    crossfeed.setAmountImmediately (amount);

    std::vector<float> same ((size_t) length, 0.0f), opposite ((size_t) length, 0.0f);
    same[0] = 1.0f;
    crossfeed.process (same.data(), opposite.data(), length);

    const auto levelAt = [] (const std::vector<float>& x, double hz)
    {
        // Goertzel's: the response at one frequency
        const double w = 2.0 * 3.14159265358979323846 * hz / rate, k = 2.0 * std::cos (w);
        double a = 0.0, b = 0.0;
        for (auto v : x)
        {
            const double next = v + k * a - b;
            b = a;
            a = next;
        }
        return (float) (10.0 * std::log10 (std::max (0.0, a * a + b * b - k * a * b) + 1.0e-12));
    };

    Response response;
    for (int i = 0; i < points; ++i)
    {
        const double hz = lowHz * std::pow (highHz / lowHz, (i + 0.5) / points);
        response.sameEar.push_back (levelAt (same, hz));
        response.oppositeEar.push_back (levelAt (opposite, hz));
    }
    return response;
}

} // namespace CrossfeedDsp
