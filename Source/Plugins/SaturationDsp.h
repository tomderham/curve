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
#include <complex>
#include <limits>
#include <vector>

//==============================================================================
/**
    The Saturation node's processing: four saturation models. Tape follows published
    measurements and Transformer is a physical model; Overdrive and Distortion are drive pedals' circuits (the node's Tube, its
    other pedal circuits, and Fuzz, run whole netlists: SaturationPedals.h):

    - Tape: the biased tape's curve between a record equalizer and its inverse, then the playback head.
    - Transformer: a core with hysteresis (Jiles-Atherton), driven through the source's and the winding's
      resistance: the lows saturate first, as the core's flux is the integral of the voltage.
    - Overdrive: an op-amp overdrive, its diodes in the feedback, in two variants.
    - Distortion: an LM308 distortion: its slew rate and bandwidth, then diodes to ground.

    Each model runs at 8x the host rate through minimum-phase IIR half-bands each way, so the node
    has a few samples of latency (latencySamples), the same for every model. Each channel has
    its own state. No allocation after prepare().
*/
namespace SaturationDsp
{
constexpr double pi = 3.14159265358979323846;

/** Every model runs at this multiple of the host rate. */
constexpr int oversampling = 8;

/** The node's latency in host samples: the half-band stages' low-frequency group delay there and
    back (4.12 samples at 100 Hz), rounded. tests/saturation-dsp measures it. */
constexpr int latencySamples = 4;

inline double smoothingFor (double seconds, double sampleRate) noexcept
{
    return 1.0 - std::exp (-1.0 / (seconds * sampleRate));
}

inline double gainFor (double db) noexcept { return std::pow (10.0, db / 20.0); }

//==============================================================================
/** The all-pass coefficients of a polyphase IIR half-band: the classic elliptic design of
    Valenzuela and Constantinides, computed as in Laurent de Soras's HIIR. transition is the
    transition band's width as a fraction of the higher rate, centred on a quarter of it.
    Even-numbered coefficients make one branch, odd-numbered the other. */
template <int order>
std::array<double, order> designHalfBand (double transition)
{
    double k = std::tan ((1.0 - 2.0 * transition) * pi / 4.0);
    k *= k;
    const double kk = std::pow (1.0 - k * k, 0.25);
    const double e = 0.5 * (1.0 - kk) / (1.0 + kk);
    const double e4 = std::pow (e, 4.0);
    const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
    const int length = 2 * order + 1;

    std::array<double, order> result {};
    for (int index = 0; index < order; ++index)
    {
        const int c1 = index + 1;
        double numerator = 0.0, denominator = 0.0;

        for (int i = 0, sign = 1;; ++i, sign = -sign)
        {
            const double term = std::pow (q, (double) (i * (i + 1))) * std::sin ((2 * i + 1) * c1 * pi / length) * sign;
            numerator += term;
            if (std::abs (term) < 1e-100) break;
        }

        for (int i = 1, sign = -1;; ++i, sign = -sign)
        {
            const double term = std::pow (q, (double) (i * i)) * std::cos (2 * i * c1 * pi / length) * sign;
            denominator += term;
            if (std::abs (term) < 1e-100) break;
        }

        const double ww = numerator * std::pow (q, 0.25) / (denominator + 0.5);
        const double w2 = ww * ww;
        const double x = std::sqrt ((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2);
        result[(size_t) index] = (1.0 - x) / (1.0 + x);
    }
    return result;
}

/**
    One half-band stage, both ways: two branches of first-order all-passes, each section
    (c + z^-1) / (1 + c z^-1) in the lower rate's z. order coefficients, computed once.
*/
template <int order>
struct HalfBand
{
    std::array<double, order> x {}, y {};
    const std::array<double, order>* c = nullptr;

    void reset() noexcept { x.fill (0.0); y.fill (0.0); }

    /** Runs a through the even sections and b through the odd ones. */
    void branches (double& a, double& b) noexcept
    {
        const auto& k = *c;
        for (size_t i = 0; i < (size_t) order; i += 2)
        {
            const double ta = (a - y[i]) * k[i] + x[i];
            x[i] = a;
            y[i] = ta;
            a = ta;

            if (i + 1 < (size_t) order)
            {
                const double tb = (b - y[i + 1]) * k[i + 1] + x[i + 1];
                x[i + 1] = b;
                y[i + 1] = tb;
                b = tb;
            }
        }
    }

    /** One sample in, two at twice the rate out (earlier first). */
    void up (double in, double& first, double& second) noexcept
    {
        first = in;
        second = in;
        branches (first, second);
    }

    /** Two samples in (earlier first), one at half the rate out. */
    double down (double first, double second) noexcept
    {
        double a = second, b = first;
        branches (a, b);
        return 0.5 * (a + b);
    }
};

/**
    The stages, each designed for what reaches it: the first (host to 2x) is flat to 18 kHz and at
    least 99 dB down from 26.1 kHz at 44.1 kHz; the later ones only have to remove the images of
    the audio band, so they're short.
*/
inline const std::array<double, 6>& stage1Coefficients() { static const auto c = designHalfBand<6> (0.09); return c; }
inline const std::array<double, 4>& stage2Coefficients() { static const auto c = designHalfBand<4> (0.25); return c; }
inline const std::array<double, 2>& stage3Coefficients() { static const auto c = designHalfBand<2> (0.37); return c; }

/** Factor x oversampling (2, 4 or 8) for one channel: the half-band stages in cascade, each way. */
template <int factor>
class Oversampler
{
public:
    static_assert (factor == 2 || factor == 4 || factor == 8, "2, 4 or 8");

    Oversampler()
    {
        up1.c = down1.c = &stage1Coefficients();
        up2.c = down2.c = &stage2Coefficients();
        up3.c = down3.c = &stage3Coefficients();
    }

    void reset() noexcept
    {
        up1.reset(); down1.reset();
        up2.reset(); down2.reset();
        up3.reset(); down3.reset();
    }

    /** One host sample in, factor samples out, in time order. */
    void up (double in, double* out) noexcept
    {
        double a[2];
        up1.up (in, a[0], a[1]);
        if constexpr (factor == 2)
        {
            out[0] = a[0];
            out[1] = a[1];
        }
        else
        {
            double b[4];
            up2.up (a[0], b[0], b[1]);
            up2.up (a[1], b[2], b[3]);
            if constexpr (factor == 4)
            {
                std::copy (b, b + 4, out);
            }
            else
            {
                for (int i = 0; i < 4; ++i)
                    up3.up (b[i], out[2 * i], out[2 * i + 1]);
            }
        }
    }

    /** Factor samples in, in time order, one host sample out. */
    double down (const double* in) noexcept
    {
        if constexpr (factor == 2)
        {
            return down1.down (in[0], in[1]);
        }
        else
        {
            double b[4];
            if constexpr (factor == 8)
                for (int i = 0; i < 4; ++i)
                    b[i] = down3.down (in[2 * i], in[2 * i + 1]);
            else
                std::copy (in, in + 4, b);

            const double a0 = down2.down (b[0], b[1]);
            const double a1 = down2.down (b[2], b[3]);
            return down1.down (a0, a1);
        }
    }

private:
    HalfBand<6> up1, down1;
    HalfBand<4> up2, down2;
    HalfBand<2> up3, down3;
};

//==============================================================================
/** A biquad, transposed direct form II. */
struct Biquad
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double s1 = 0.0, s2 = 0.0;

    void reset() noexcept { s1 = s2 = 0.0; }

    double process (double x) noexcept
    {
        const double y = b0 * x + s1;
        s1 = b1 * x - a1 * y + s2;
        s2 = b2 * x - a2 * y;
        return y;
    }

    void setCoefficients (double nb0, double nb1, double nb2, double na1, double na2) noexcept
    {
        b0 = nb0; b1 = nb1; b2 = nb2; a1 = na1; a2 = na2;
    }

    void setHighPass (double hz, double q, double sampleRate) noexcept
    {
        const double k = std::tan (pi * hz / sampleRate);
        const double norm = 1.0 / (1.0 + k / q + k * k);
        setCoefficients (norm, -2.0 * norm, norm, 2.0 * (k * k - 1.0) * norm, (1.0 - k / q + k * k) * norm);
    }

    void setLowPass (double hz, double q, double sampleRate) noexcept
    {
        const double k = std::tan (pi * std::min (hz, 0.45 * sampleRate) / sampleRate);
        const double norm = 1.0 / (1.0 + k / q + k * k);
        setCoefficients (k * k * norm, 2.0 * k * k * norm, k * k * norm, 2.0 * (k * k - 1.0) * norm, (1.0 - k / q + k * k) * norm);
    }

    /** A peaking filter with a linear gain at hz (the cookbook form). */
    void setPeak (double hz, double q, double gain, double sampleRate) noexcept
    {
        const double a = std::sqrt (std::max (0.0, gain));
        const double w = 2.0 * pi * hz / sampleRate;
        const double alpha = std::sin (w) / (2.0 * q);
        const double c2 = -2.0 * std::cos (w);
        const double a0 = 1.0 + alpha / a;
        setCoefficients ((1.0 + alpha * a) / a0, c2 / a0, (1.0 - alpha * a) / a0, c2 / a0, (1.0 - alpha / a) / a0);
    }
};

/** The DC high-pass every model ends with: 2nd-order Butterworth at 10 Hz. */
constexpr double dcBlockerHz = 10.0;

inline void setDcBlocker (Biquad& b, double sampleRate) noexcept
{
    b.setHighPass (dcBlockerHz, 1.0 / std::sqrt (2.0), sampleRate);
}

/** A 20 ms one-pole glide toward a target. */
struct Smoothed
{
    double current = 0.0, target = 0.0;
    void snap() noexcept       { current = target; }
    void step (double k) noexcept { current += k * (target - current); }
    bool moving() const noexcept  { return std::abs (target - current) > 1e-9 * std::max (1.0, std::abs (target)); }
};

/** The input, or 0 if it's NaN or infinite, so a bad sample upstream can't poison the filters' state. */
inline double finiteOrZero (float x) noexcept { return std::isfinite (x) ? (double) x : 0.0; }

/** A soft limit: linear up to knee x limit, then a tanh curve into the limit (smooth, never past it). */
inline double softLimit (double x, double limit, double knee) noexcept
{
    const double start = knee * limit, a = std::abs (x);
    if (a <= start)
        return x;
    const double span = limit - start;
    return std::copysign (start + span * std::tanh ((a - start) / span), x);
}

//==============================================================================
/**
    Level matching. Drive divides the output by its own gain, which keeps quiet sounds at the same
    level; but loud ones are pinned at the model's ceiling, so they'd get quieter as Drive rises
    (by 5 dB at -3 dBFS and Drive +12 on Tape). Instead, each model keeps a reference sine
    (1 kHz at -12 dBFS) at the same level: it runs its own nonlinearity on the reference whenever a
    control changes, and divides by the gain it measures. Bounded to +-12 dB. The models that take
    long to measure spread it over several blocks (see SpreadLevelMatch).
*/
constexpr double referenceAmplitude = 0.25;
constexpr double referenceHz = 1000.0;
constexpr double maxLevelMatch = 4.0;

/** The rate the reference runs at, whatever the host's: 8x 48 kHz. The models are close to
    rate-independent, and a fixed rate keeps the cost of a control change (it runs on the audio
    thread) from growing with the sample rate. */
constexpr double referenceRate = 384000.0;

/** The RMS gain of a step (one sample in, one out, at rate) on the reference sine, over its 3rd and
    4th cycles, measured in as many parts as wanted. withoutDc leaves out the output's mean, for a
    model whose output carries DC that its DC blocker removes, too slowly to have settled in the
    reference's four cycles. hz: another tone than the reference's. */
struct SineMeasurement
{
    void start (double rate, bool leaveOutDc = false, double hz = referenceHz) noexcept
    {
        perCycle = std::max (8, (int) std::lround (rate / hz));
        withoutDc = leaveOutDc;
        at = 0;
        in = out = sum = 0.0;
    }

    bool finished() const noexcept { return at >= 4 * perCycle; }

    /** Up to maxSteps of it, which this many are taken off; true when it has finished. */
    template <typename Step>
    bool advance (int& maxSteps, Step&& step) noexcept
    {
        for (; maxSteps > 0 && ! finished(); --maxSteps, ++at)
        {
            const double x = referenceAmplitude * std::sin (2.0 * pi * (double) at / (double) perCycle);
            const double y = step (x);
            if (at >= 2 * perCycle)
            {
                in += x * x;
                out += y * y;
                sum += y;
            }
        }
        return finished();
    }

    double gain() const noexcept
    {
        const double power = withoutDc ? out - sum * sum / (2.0 * perCycle) : out;
        return std::sqrt (std::max (power, 0.0) / std::max (in, 1e-30));
    }

private:
    int perCycle = 8, at = 0;
    double in = 0.0, out = 0.0, sum = 0.0;
    bool withoutDc = false;
};

/** The same, all at once. */
template <typename Step>
double referenceGain (double rate, Step&& step, bool withoutDc = false, double hz = referenceHz) noexcept
{
    SineMeasurement m;
    m.start (rate, withoutDc, hz);
    int all = std::numeric_limits<int>::max();
    m.advance (all, step);
    return m.gain();
}

/** Whether a control has moved since the level match was computed. */
inline bool moved (double a, double b) noexcept { return std::abs (a - b) > 1e-9; }

inline double levelMatchFor (double gain) noexcept
{
    return std::clamp (1.0 / std::max (gain, 1e-9), 1.0 / maxLevelMatch, maxLevelMatch);
}

/**
    A level match measured over several blocks, too much work for one: Reference runs the model on
    its reference, for some controls, in parts. The model stays at the controls last measured until
    the next have been, and then goes to them and their level together: Drive never gets ahead of
    its match, which would be as loud as Drive is far.

    Reference has start (controls), advance (maxSteps) (true once it has finished), gain(), and
    isSame (controls, controls), whether the two have the same gain.
*/
template <typename Controls, typename Reference>
class SpreadLevelMatch
{
public:
    static constexpr int allSteps = std::numeric_limits<int>::max();

    /** Whether it's been measured for these controls. */
    bool isFor (const Controls& c) const noexcept { return measured && ! active && Reference::isSame (matched, c); }

    void forget() noexcept { measured = active = false; }

    /** Starts measuring when the controls have moved since the last time, or goes on with the
        measurement in progress, whose controls stay as they were. True when one has just finished:
        controls() are now what the model should run at, with gain(). */
    bool update (const Controls& target, int maxSteps) noexcept
    {
        if (! active)
        {
            if (isFor (target))
                return false;
            matched = target;
            active = true;
            reference.start (matched);
        }
        if (! reference.advance (maxSteps))
            return false;
        active = false;
        return measured = true;
    }

    const Controls& controls() const noexcept { return matched; }
    double gain() const noexcept { return reference.gain(); }

private:
    Controls matched;
    Reference reference;
    bool measured = false, active = false;
};

//==============================================================================
/** A radix-2 FFT in place (size a power of two); inverse unscaled. */
inline void fft (std::vector<std::complex<double>>& a, bool inverse)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap (a[i], a[j]);
    }

    for (size_t length = 2; length <= n; length <<= 1)
    {
        const double angle = 2.0 * pi / (double) length * (inverse ? 1.0 : -1.0);
        const std::complex<double> w (std::cos (angle), std::sin (angle));
        for (size_t i = 0; i < n; i += length)
        {
            std::complex<double> wn (1.0, 0.0);
            for (size_t j = 0; j < length / 2; ++j)
            {
                const auto u = a[i + j], v = a[i + j + length / 2] * wn;
                a[i + j] = u + v;
                a[i + j + length / 2] = u - v;
                wn *= w;
            }
        }
    }
}

//==============================================================================
/**
    Magnetic hysteresis, by the Jiles-Atherton equation as in Chowdhury's tape model (DAFx 2019).
    Transformer's core and Tape Echo's tape use it; Tape doesn't (see TapeModel).
*/
struct Magnetics
{
    static constexpr double pinning = 0.47875;          // k
    static constexpr double coupling = 1.6e-3;          // alpha
    static constexpr double fieldLimit = 8.0;           // H is clipped here, for the solver's stability
    static constexpr double magnetizationLimit = 20.0;  // beyond it (or NaN) the state resets

    struct Parameters
    {
        double ms = 1.25, a = 1.25 / 3.01, c = 0.697, nc = 0.303;
        double msOverA = 3.01, cMsOverA = 2.1;

        void cook (double saturationAmount, double biasAmount) noexcept
        {
            ms = 0.5 + 1.5 * (1.0 - saturationAmount);
            a = ms / (0.01 + 6.0 * 0.5);
            c = std::max (0.0, std::sqrt (std::max (0.0, biasAmount)) - 0.01);   // c < 0 would invert quiet signals
            nc = 1.0 - c;
            msOverA = ms / a;
            cMsOverA = c * msOverA;
        }
    };

    /** dM/dt (Chowdhury's form of the Jiles-Atherton equation). */
    static double magnetizationRate (double m, double h, double hDot, const Parameters& p) noexcept
    {
        const double q = (h + coupling * m) / p.a;
        double langevin, langevinSlope;
        if (std::abs (q) < 1e-2)
        {
            const double q2 = q * q;
            langevin = q * (1.0 / 3.0 - q2 / 45.0);
            langevinSlope = 1.0 / 3.0 - q2 / 15.0;
        }
        else
        {
            const double coth = 1.0 / std::tanh (q);
            langevin = coth - 1.0 / q;
            langevinSlope = 1.0 / (q * q) - coth * coth + 1.0;
        }

        const double mDiff = p.ms * langevin - m;
        const double delta = hDot >= 0.0 ? 1.0 : -1.0;
        const double deltaM = (delta > 0.0 && mDiff > 0.0) || (delta < 0.0 && mDiff < 0.0) ? 1.0 : 0.0;

        // Its denominator would reach 0, and change sign, if M lagged its anhysteretic by nc k /
        // alpha (3 at a bias of 1 and a saturation of 0): not seen, as the reversible part keeps M close,
        // but held at a quarter of its resting size, its own sign, so it can't
        const double denominator = p.nc * delta * pinning - coupling * mDiff;
        const double least = 0.25 * p.nc * pinning;
        const double f1 = p.nc * deltaM * mDiff / (delta > 0.0 ? std::max (denominator, least) : std::min (denominator, -least));
        const double f2 = p.cMsOverA * langevinSlope;
        const double f3 = 1.0 - coupling * f2;
        return hDot * (f1 + f2) / f3;
    }

    struct Hysteresis
    {
        double m = 0.0, h = 0.0, hDot = 0.0;

        void reset() noexcept { m = h = hDot = 0.0; }

        /** One step at the rate whose period is t: 2nd-order Runge-Kutta, with a damped derivative.
            A step that moves the field by more than a quarter of a is split into equal sub-steps
            (H and dH/dt interpolated), which keeps the solver stable on loud high frequencies. */
        double process (double hNew, double t, const Parameters& p) noexcept
        {
            constexpr double damping = 0.75;
            double hDotNew = (1.0 + damping) / t * (hNew - h) - damping * hDot;

            const int steps = std::clamp ((int) std::ceil (std::abs (hNew - h) / (0.25 * p.a)), 1, 16);
            const double dt = t / steps;
            double mNew = m;
            for (int i = 0; i < steps; ++i)
            {
                const double u0 = (double) i / steps, u1 = (double) (i + 1) / steps;
                const double h0 = h + u0 * (hNew - h), h1 = h + u1 * (hNew - h);
                const double d0 = hDot + u0 * (hDotNew - hDot), d1 = hDot + u1 * (hDotNew - hDot);
                const double k1 = dt * magnetizationRate (mNew, h0, d0, p);
                const double k2 = dt * magnetizationRate (mNew + 0.5 * k1, 0.5 * (h0 + h1), 0.5 * (d0 + d1), p);
                mNew += k2;
            }

            if (! (std::abs (mNew) <= magnetizationLimit))   // NaN or runaway
            {
                mNew = 0.0;
                hDotNew = 0.0;
            }

            m = mNew;
            h = hNew;
            hDot = hDotNew;
            return mNew;
        }
    };
};

//==============================================================================
/**
    Tape: a studio machine, recording and playing back.

    With its bias on, a piece of tape is magnetized once, as it leaves the record head, and keeps
    no memory of the sound before it: what stays on it follows the anhysteretic curve, here the
    Langevin function. So the tape is a curve, not a hysteresis loop. Its maximum output, and how
    much sooner it saturates at 10 kHz and above, follow a high-output studio tape's data sheet at
    each speed: a record equalizer lifts the highs before the curve, and its exact inverse follows.

    Bias at its middle is the data sheet's. Below it the tape distorts sooner and gets brighter;
    above it, it loses highs, and is a little cleaner.

    Then the playback head: its bump, the dip above it and the roll-off below, from published
    measurements of studio machines. All three move with the speed. The highs are nearly flat, as a
    machine's are once it's aligned.
*/
struct TapeControls
{
    double bias = 0.5;         // 0-1, 0.5 the tape's proper bias
    int speed = 1;             // 0: 7.5 ips, 1: 15 ips, 2: 30 ips
    double driveDb = 0.0;
};

/** The tape's magnetization against the field, in units of the curve's own scale: the Langevin
    function, with a share u of it that saturates early when there's too little bias. */
struct TapeCurve
{
    static constexpr double early = 3.0;   // how much sooner that share saturates

    static double langevin (double q) noexcept
    {
        if (std::abs (q) < 0.05)
        {
            const double q2 = q * q;
            return q * (1.0 / 3.0 - q2 * (1.0 / 45.0 - q2 * 2.0 / 945.0));
        }
        return 1.0 / std::tanh (q) - 1.0 / q;
    }

    /** The Langevin function's integral, ln (sinh q / q). */
    static double integral (double q) noexcept
    {
        const double a = std::abs (q);
        if (a < 0.05)
        {
            const double q2 = q * q;
            return q2 * (1.0 / 6.0 - q2 * (1.0 / 180.0 - q2 / 2835.0));
        }
        return a + std::log ((1.0 - std::exp (-2.0 * a)) / (2.0 * a));
    }

    static double value (double q, double u) noexcept
    {
        const double y = langevin (q);
        return u > 0.0 ? y + u * (langevin (early * q) / early - y) : y;
    }

    static double integralOf (double q, double u) noexcept
    {
        const double y = integral (q);
        return u > 0.0 ? y + u * (integral (early * q) / (early * early) - y) : y;
    }
};

/** The playback head's response at the lows. */
struct TapeHead
{
    static double bumpHz (double ips) noexcept    { return 42.0 * ips / 15.0; }
    static double dipHz (double ips) noexcept     { return 85.0 * ips / 15.0; }
    static double rollOffHz (double ips) noexcept { return 18.0 * ips / 15.0; }
    static constexpr double bumpDb = 2.0, dipDb = -0.8;

    void prepare (double ips, double sampleRate) noexcept
    {
        bump.setPeak (bumpHz (ips), 0.9, gainFor (bumpDb), sampleRate);
        dip.setPeak (dipHz (ips), 1.2, gainFor (dipDb), sampleRate);
        rollOff.setHighPass (rollOffHz (ips), 1.0 / std::sqrt (2.0), sampleRate);
    }

    void reset() noexcept { bump.reset(); dip.reset(); rollOff.reset(); }
    double process (double x) noexcept { return rollOff.process (dip.process (bump.process (x))); }

    Biquad bump, dip, rollOff;
};

template <int factor>
class TapeModel
{
public:
    static constexpr double speedsIps[3] = { 7.5, 15.0, 30.0 };

    // Per speed. The record equalizer, (1 + s / zero) / (1 + s / pole): at 15 and 30 ips the zero is
    // the NAB standard's 50 us. The maximum output at 7.5 ips is 2.5 dB lower. treble: the corner of
    // what the machine loses
    static constexpr double recordZeroHz[3] = { 1850.0, 3183.0, 3183.0 };
    static constexpr double recordPoleHz[3] = { 60000.0, 20000.0, 20000.0 };
    static constexpr double kneeField = 1.25 / 3.01;   // the field that brings the curve to its knee
    static constexpr double headroom[3] = { 0.75, 1.0, 1.0 };
    static constexpr double trebleHz[3] = { 20000.0, 40000.0, 80000.0 };

    // Bias, at the ends of its range: 6 dB under and 4 dB over the proper bias
    static constexpr double underEarlyShare = 0.45;    // of the curve
    static constexpr double underTreble = 2.8;         // a shelf's lift, as a gain less 1
    static constexpr double underTrebleHz = 25000.0;
    static constexpr double overTrebleHz = 12700.0;    // a low-pass's corner
    static constexpr double overSensitivityDb = -1.5;

    static constexpr double fieldLimit = 1000.0;       // only bad input gets here

    /** What the controls set. All of it glides, so that nothing jumps. */
    struct Parameters
    {
        double scale = kneeField;      // the field that brings the curve to its knee
        double early = 0.0;            // the curve's early share
        double sensitivity = 1.0;
        double zero = 0.0, pole = 0.0; // the record equalizer's corners
        double lift = 0.0;             // under-bias's treble
        double loss = 0.0;             // 1 / the low-pass's corner

        static Parameters of (const TapeControls& c) noexcept
        {
            const auto speed = (size_t) std::clamp (c.speed, 0, 2);
            const double bias = std::clamp (c.bias, 0.0, 1.0);
            const double under = std::max (0.0, 1.0 - 2.0 * bias), over = std::max (0.0, 2.0 * bias - 1.0);
            const double lost = over / overTrebleHz, machine = 1.0 / trebleHz[speed];

            Parameters p;
            p.scale = kneeField * headroom[speed];
            p.early = underEarlyShare * under;
            p.sensitivity = gainFor (overSensitivityDb * over);
            p.zero = recordZeroHz[speed];
            p.pole = recordPoleHz[speed];
            p.lift = underTreble * under;
            p.loss = std::sqrt (lost * lost + machine * machine);
            return p;
        }

        /** Moves that share of the way to t; false once there. */
        bool glide (const Parameters& t, double share) noexcept
        {
            bool moving = false;
            const auto approach = [&] (double& value, double to)
            {
                if (std::abs (to - value) <= 0.0)
                    return;
                value += share * (to - value);
                if (std::abs (to - value) <= 1e-7 * std::abs (to) + 1e-12)
                    value = to;
                moving = true;
            };
            approach (scale, t.scale);
            approach (early, t.early);
            approach (sensitivity, t.sensitivity);
            approach (zero, t.zero);
            approach (pole, t.pole);
            approach (lift, t.lift);
            approach (loss, t.loss);
            return moving;
        }
    };

    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate;
        smoothing = smoothingFor (0.02, sampleRate);
        fadeStep = 1.0 / (0.02 * sampleRate);

        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        for (auto& ch : channels)
        {
            for (size_t s = 0; s < 3; ++s)
                ch.heads[s].prepare (speedsIps[s], sampleRate);
            setDcBlocker (ch.dc, sampleRate);
        }
        reset();
    }

    void reset()
    {
        applyTargets();
        matched = {};
        matchedOnce = false;
        updateLevelMatch();
        levelMatch.snap();
        drive.snap();
        parameters = targetParameters;
        cook();
        gliding = false;
        activeSpeed = previousSpeed = target.speed;
        fade = 1.0;

        for (auto& ch : channels)
        {
            ch.os.reset();
            ch.dc.reset();
            for (auto& h : ch.heads)
                h.reset();
            ch.record = ch.lift = ch.playback = ch.loss = ch.field = 0.0;
        }
    }

    void setControls (const TapeControls& c) noexcept { target = c; }
    const TapeControls& controls() const noexcept { return target; }

    /** The reference sine's gain through the tape at these controls, after ÷ Drive. */
    double referenceGainFor (const TapeControls& c) const noexcept
    {
        const auto p = Parameters::of (c);
        // The record equalizer's lift at the reference's own frequency; its inverse takes it off again
        const double z = referenceHz / p.zero, q = referenceHz / p.pole;
        const double lift = std::sqrt ((1.0 + z * z) / (1.0 + q * q));
        const double g = gainFor (c.driveDb) * p.sensitivity * lift;
        return referenceGain (referenceRate, [&] (double x) { return 3.0 * p.scale * TapeCurve::value (g * x / p.scale, p.early); })
                 / (lift * gainFor (c.driveDb));
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        applyTargets();
        updateLevelMatch();
        if (target.speed != activeSpeed && fade >= 1.0)
        {
            previousSpeed = activeSpeed;
            activeSpeed = target.speed;
            fade = 0.0;
        }
        gliding = true;   // the targets may have moved

        const int count = std::min (numChannels, (int) channels.size());
        for (int n = 0; n < numSamples; ++n)
        {
            drive.step (smoothing);
            levelMatch.step (smoothing);
            if (gliding)
            {
                gliding = parameters.glide (targetParameters, smoothing);
                if (gliding)
                    cook();
            }

            const double fading = fade < 1.0 ? fade : 1.0;
            const double compensation = levelMatch.current / drive.current;

            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                double fast[factor];
                ch.os.up (drive.current * finiteOrZero (data[c][n]), fast);
                for (auto& v : fast)
                    v = tape (ch, std::clamp (v, -fieldLimit, fieldLimit));
                const double m = ch.dc.process (ch.os.down (fast));

                // Every speed's head keeps running, so one switched to has no stale state
                double heads[3];
                for (size_t s = 0; s < 3; ++s)
                    heads[s] = ch.heads[s].process (m);
                double y = heads[(size_t) activeSpeed];
                if (fading < 1.0)
                    y = heads[(size_t) previousSpeed] + fading * (y - heads[(size_t) previousSpeed]);

                data[c][n] = (float) (y * compensation);
            }

            if (fade < 1.0)
                fade = std::min (1.0, fade + fadeStep);
        }
    }

private:
    struct Channel
    {
        Oversampler<factor> os;
        double record = 0.0, lift = 0.0, playback = 0.0, loss = 0.0;   // the one-pole filters' states
        double field = 0.0;                                            // the curve's last input
        Biquad dc;
        std::array<TapeHead, 3> heads;
    };

    /** A one-pole low-pass (trapezoidal) with g / (1 + g). The equalizers are built on it. */
    static double lowPass (double x, double& state, double g) noexcept
    {
        const double v = (x - state) * g, y = v + state;
        state = y + v;
        return y;
    }

    /** One sample at the oversampled rate. */
    double tape (Channel& ch, double x) const noexcept
    {
        // Record: the equalizer's lift, and under-bias's own, which nothing takes off again
        double h = x + k.recordLift * (x - lowPass (x, ch.record, k.pole));
        if (k.biasLift > 0.0)
            h += k.biasLift * (h - lowPass (h, ch.lift, k.bias));
        h *= k.field;

        // The curve, averaged between one sample and the next (its integral's slope), so that far
        // less of what it adds above the fast rate folds back
        const double from = ch.field, step = h - from;
        ch.field = h;
        const double m = std::abs (step) < 1e-4 ? TapeCurve::value (0.5 * (h + from), parameters.early)
                                                : (TapeCurve::integralOf (h, parameters.early) - TapeCurve::integralOf (from, parameters.early)) / step;

        // Playback: the equalizer's exact inverse, and the treble that's lost
        const double y = k.output * m;
        const double flat = y + k.playbackLift * (y - lowPass (y, ch.playback, k.zero));
        return lowPass (flat, ch.loss, k.loss);
    }

    /** The filters' coefficients, from the parameters. The corners aren't prewarped, so the record
        equalizer and its inverse cancel exactly. */
    void cook() noexcept
    {
        const double w = pi / (factor * sampleRate);
        const auto coefficient = [] (double g) { return g / (1.0 + g); };
        k.pole = coefficient (w * parameters.pole);
        k.zero = coefficient (w * parameters.zero);
        k.recordLift = parameters.pole / parameters.zero - 1.0;
        k.playbackLift = parameters.zero / parameters.pole - 1.0;
        k.bias = coefficient (w * underTrebleHz);
        k.biasLift = parameters.lift;
        k.loss = coefficient (w / parameters.loss);
        k.field = parameters.sensitivity / parameters.scale;
        k.output = 3.0 * parameters.scale;   // unity for quiet sounds: the curve's slope is 1 / 3
    }

    void applyTargets() noexcept
    {
        target.speed = std::clamp (target.speed, 0, 2);
        drive.target = gainFor (target.driveDb);
        targetParameters = Parameters::of (target);
    }

    void updateLevelMatch() noexcept
    {
        if (matchedOnce && ! moved (matched.driveDb, target.driveDb) && ! moved (matched.bias, target.bias) && matched.speed == target.speed)
            return;
        matched = target;
        matchedOnce = true;
        levelMatch.target = levelMatchFor (referenceGainFor (target));
    }

    struct Coefficients
    {
        double pole = 0.0, zero = 0.0, recordLift = 0.0, playbackLift = 0.0, bias = 0.0, biasLift = 0.0, loss = 0.0;
        double field = 1.0, output = 1.0;
    };

    TapeControls target, matched;
    bool matchedOnce = false, gliding = false;
    Smoothed drive, levelMatch;
    Parameters parameters, targetParameters;
    Coefficients k;
    std::vector<Channel> channels;
    double sampleRate = 48000.0, smoothing = 0.0, fadeStep = 0.0, fade = 1.0;
    int activeSpeed = 1, previousSpeed = 1;
};

using Tape = TapeModel<oversampling>;

//==============================================================================
/**
    Transformer: a line amplifier into a transformer's primary. The core's flux is the integral of
    the voltage across it, so the lows saturate it first, and more the lower they go; the current
    that magnetizes it drops across the source's and the winding's resistance, which is the
    distortion. With x the amplifier's output, h the magnetizing field and M(h) the core's
    magnetization, with hysteresis (see Magnetics), saturating at 1:

        d (M(h) + air h) / dt = k x - r (h - bias),        y = x - (r / k) (h - bias)

    k sets where the core saturates (a full-scale sine at k / 2 pi Hz). air is the inductance the
    winding keeps with its core saturated, which limits how far the lows collapse. bias is a little
    direct current through the winding, for even harmonics. r / k is fixed, so a smaller core also
    has less inductance and a higher low-frequency corner. The amplifier runs out of swing at high
    Drive, softly, and the winding's leakage and capacitance make a small resonance above the audio
    band. Midpoint rule, oversampled, a step that moves the flux far split into sub-steps: saturated,
    the core's rate is r / air, slow against a step, so the equation isn't stiff.
*/
struct TransformerControls
{
    double coreSize = 0.5;   // 0 small to 1 large
    double driveDb = 0.0;
};

template <int factor>
class TransformerModel
{
public:
    static constexpr double smallCoreHz = 1800.0;    // where a full-scale sine saturates it, Core Size 0%
    static constexpr double defaultCoreHz = 450.0;   // Core Size 50%
    static constexpr double largeCoreHz = 225.0;     // Core Size 100%

    static constexpr double resistance = 0.012;      // r / k
    static constexpr double airInductance = 0.03;
    static constexpr double biasField = 0.3;
    static constexpr double amplifierSwing = 1.5;    // 1 = 0 dBFS at Drive 0 dB
    static constexpr double fieldScale = 0.4;        // the hysteresis's a
    static constexpr double reversible = 0.4;        // ... and c
    static constexpr double resonanceHz = 30000.0, resonanceQ = 0.9;
    static constexpr double lowReferenceHz = 110.0, lowReferenceRate = 96000.0;

    /** Where a full-scale sine starts to saturate the core, for a Core Size: a smooth curve (quadratic in
        log frequency) through the three points above. */
    static double onsetHz (double coreSize) noexcept
    {
        const double s = std::clamp (coreSize, 0.0, 1.0);
        const double l0 = std::log (smallCoreHz), l1 = std::log (defaultCoreHz), l2 = std::log (largeCoreHz);
        return std::exp (l0 * 2.0 * (s - 0.5) * (s - 1.0) - l1 * 4.0 * s * (s - 1.0) + l2 * 2.0 * s * (s - 0.5));
    }

    /** The low-frequency corner of a quiet sound, for an onset: r over the core's resting
        inductance, which is the slope of its reversible magnetization at the bias. */
    static double cornerHz (double onset) noexcept
    {
        const double q = biasField / fieldScale, coth = 1.0 / std::tanh (q);
        return resistance * onset / (reversible / fieldScale * (1.0 / (q * q) - coth * coth + 1.0) + airInductance);
    }

    struct Core
    {

        double h = biasField, m = 0.0;
        Magnetics::Parameters parameters;

        Core() noexcept
        {
            parameters.ms = 1.0;
            parameters.a = fieldScale;
            parameters.c = reversible;
            parameters.nc = 1.0 - reversible;
            parameters.msOverA = 1.0 / fieldScale;
            parameters.cMsOverA = reversible / fieldScale;
            reset();
        }

        void reset() noexcept
        {
            // At rest under the bias, on the anhysteretic curve: elsewhere it would drift to it
            h = biasField;
            m = (1.0 / std::tanh (biasField / fieldScale) - fieldScale / biasField);
        }

        /** dh/dt with volts k x across the primary and r in series; dM/dt in magnetization. */
        double fieldRate (double field, double magnetized, double volts, double r, double& magnetization) const noexcept
        {
            const double across = volts - r * (field - biasField), direction = across >= 0.0 ? 1.0 : -1.0;
            const double slope = std::max (0.0, direction * Magnetics::magnetizationRate (magnetized, field, direction, parameters));
            const double rate = across / (slope + airInductance);
            magnetization = slope * rate;
            return rate;
        }

        /** One step at period t, with k (onset) in rad/s; returns y. */
        double process (double in, double onset, double t) noexcept
        {
            const double x = softLimit (in, amplifierSwing, 0.5);
            const double volts = onset * x, r = resistance * onset;
            const int steps = std::clamp ((int) std::ceil (std::abs (volts) * t / 0.05), 1, 16);
            const double dt = t / steps;
            for (int i = 0; i < steps; ++i)
            {
                double dm1, dm2;
                const double dh1 = fieldRate (h, m, volts, r, dm1);
                const double dh2 = fieldRate (h + 0.5 * dt * dh1, m + 0.5 * dt * dm1, volts, r, dm2);
                h += dt * dh2;
                m += dt * dm2;
            }
            if (! (std::isfinite (h) && std::isfinite (m)))   // NaN in the state: start afresh
            {
                reset();
                return 0.0;
            }
            return x - resistance * (h - biasField);
        }
    };

    /** The gain through the core, after / Drive: the reference sine's and a low tone's, which
        loses level as the core saturates, averaged in dB. */
    class Reference
    {
    public:
        static bool isSame (const TransformerControls& a, const TransformerControls& b) noexcept
        {
            return ! moved (a.driveDb, b.driveDb) && ! moved (a.coreSize, b.coreSize);
        }

        void start (const TransformerControls& c) noexcept
        {
            drive = gainFor (c.driveDb);
            k = 2.0 * pi * onsetHz (c.coreSize);
            sine.start (referenceRate, true);
            low.start (lowReferenceRate, true, lowReferenceHz);
            sineCore = lowCore = Core {};
        }

        bool advance (int maxSteps) noexcept
        {
            return sine.advance (maxSteps, [this] (double x) { return sineCore.process (drive * x, k, 1.0 / referenceRate) / drive; })
                && low.advance (maxSteps, [this] (double x) { return lowCore.process (drive * x, k, 1.0 / lowReferenceRate) / drive; });
        }

        double gain() const noexcept { return std::sqrt (sine.gain() * low.gain()); }

    private:
        SineMeasurement sine, low;
        Core sineCore, lowCore;
        double drive = 1.0, k = 1.0;
    };

    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate;
        period = 1.0 / (factor * sampleRate);
        smoothing = smoothingFor (0.02, sampleRate);
        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        for (auto& ch : channels)
        {
            setDcBlocker (ch.dc, sampleRate);
            ch.resonance.setLowPass (resonanceHz, resonanceQ, factor * sampleRate);
        }
        match.forget();
        reset();
        updateLevelMatch (match.allSteps);
        appear.snap();
    }

    /** Starts afresh. On the audio thread too, so the level match made for these controls is kept;
        when there isn't one it's measured over the next blocks, and the sound fades in at it. */
    void reset()
    {
        const bool matchKept = match.isFor (target);
        if (! matchKept)
            match.forget();
        appear.target = matchKept ? 1.0 : 0.0;
        appear.snap();
        goTo (target);
        levelMatch.snap();
        drive.snap();
        coreSize.snap();
        updateCore();
        for (auto& ch : channels)
        {
            ch.os.reset();
            ch.core.reset();
            ch.resonance.reset();
            ch.dc.reset();
        }
    }

    void setControls (const TransformerControls& c) noexcept { target = c; }
    const TransformerControls& controls() const noexcept { return target; }

    /** The reference's gain at these controls (see Reference). */
    double referenceGainFor (const TransformerControls& c) const noexcept
    {
        Reference r;
        r.start (c);
        r.advance (match.allSteps);
        return r.gain();
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        updateLevelMatch (std::max (512, 6 * numSamples));
        const int count = std::min (numChannels, (int) channels.size());

        for (int n = 0; n < numSamples; ++n)
        {
            drive.step (smoothing);
            levelMatch.step (smoothing);
            appear.step (smoothing);
            if (coreSize.moving())
            {
                coreSize.step (smoothing);
                updateCore();
            }
            const double compensation = appear.current * levelMatch.current / drive.current;

            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                double fast[factor];
                ch.os.up (drive.current * finiteOrZero (data[c][n]), fast);
                for (auto& v : fast)
                    v = ch.resonance.process (ch.core.process (v, k, period));
                data[c][n] = (float) (ch.dc.process (ch.os.down (fast)) * compensation);
            }
        }
    }

private:
    struct Channel
    {
        Oversampler<factor> os;
        Core core;
        Biquad resonance, dc;
    };

    void goTo (const TransformerControls& c) noexcept
    {
        drive.target = gainFor (c.driveDb);
        coreSize.target = std::clamp (c.coreSize, 0.0, 1.0);
    }

    void updateCore() noexcept { k = 2.0 * pi * onsetHz (coreSize.current); }

    void updateLevelMatch (int maxSteps) noexcept
    {
        if (! match.update (target, maxSteps))
            return;
        goTo (match.controls());
        levelMatch.target = levelMatchFor (match.gain());
        if (appear.target < 1.0)   // the first since a reset, from silence
        {
            appear.target = 1.0;
            drive.snap();
            levelMatch.snap();
        }
    }

    TransformerControls target;
    SpreadLevelMatch<TransformerControls, Reference> match;
    Smoothed drive, coreSize, levelMatch;
    Smoothed appear;   // 0 until there's a level match, then 1
    std::vector<Channel> channels;
    double sampleRate = 48000.0, period = 1.0 / (factor * 48000.0), smoothing = 0.0, k = 1.0;
};

using Transformer = TransformerModel<oversampling>;

//==============================================================================
/**
    The pedal models, Overdrive and Distortion: the circuits of classic op-amp drive pedals, in volts.
    0 dBFS is 3.16 V peak at the pedal's input (+10 dB on 1 V): with it, Drive 0 dB breaks a pedal up
    at the same settings as a pedal maker's own software model of it (compared by ear,
    matched within a dB or two).

    The nonlinear stages run at the oversampled rate, each solved per sample (the theta method,
    with one bracketed Newton solve). The linear filters before them run at the host rate; the ones
    after them that load a nonlinearity, or that shape the treble, run at the oversampled rate.
*/
namespace Pedal
{
constexpr double voltsAtFullScale = 3.16227766;   // +10 dB on 1 V
constexpr double inputLimit = 50.0;          // volts: far past any rail, it only keeps the state finite
constexpr double thermalVoltage = 0.02585;   // kT/q at 27 °C

/** A silicon switching diode (1N914, 1N4148, 1S2473): the common SPICE model. */
constexpr double diodeSaturationCurrent = 2.52e-9;
constexpr double diodeEmission = 1.752;

/** The solver's limit on a diode pair's voltage: far past where they conduct, so exp stays finite. */
constexpr double diodeVoltageLimit = 3.0;

/** The theta method's weight on the new sample: 0.5, the trapezoidal rule. The diodes are stiff,
    and the trapezoidal rule doesn't damp stiff modes, but more weight (0.55) measured no different
    in the top octave of the oversampled rate, even on a full-scale square, and was a little less
    accurate at 15 kHz. */
constexpr double theta = 0.5;

/** Antiparallel diodes: `forward` in series conduct for v > 0, `reverse` for v < 0. The current,
    and its slope in `slope`. */
inline double diodePair (double v, int forward, int reverse, double& slope) noexcept
{
    const double vf = forward * diodeEmission * thermalVoltage, vr = reverse * diodeEmission * thermalVoltage;
    const double ef = std::exp (v / vf), er = forward == reverse ? 1.0 / ef : std::exp (-v / vr);
    slope = diodeSaturationCurrent * (ef / vf + er / vr);
    return diodeSaturationCurrent * (ef - er);
}

/** Solves a v + b I(v) = c for v, with I a diode pair and a, b > 0. The left side rises
    monotonically, so the root is unique, and it lies between 0 and c / a: bracketed Newton from
    `guess`, bisecting whenever Newton leaves the bracket. */
inline double solveDiodes (double a, double b, double c, int forward, int reverse, double guess) noexcept
{
    double low = std::max (std::min (0.0, c / a), -diodeVoltageLimit);
    double high = std::min (std::max (0.0, c / a), diodeVoltageLimit);
    double v = std::clamp (guess, low, high);

    for (int i = 0; i < 50; ++i)
    {
        double slope;
        const double g = a * v + b * diodePair (v, forward, reverse, slope) - c;
        const double step = g / (a + b * slope);
        if (std::abs (step) < 1e-10)
            return v - step;
        if (g > 0.0) high = v; else low = v;
        v -= step;
        if (! (v >= low && v <= high))
            v = 0.5 * (low + high);   // Newton left the bracket: bisect
    }
    return v;
}

/** A special-taper "W" pot: steep in the first and last thirds of the turn, flat around the middle. */
inline double wTaper (double position) noexcept
{
    const double u = 2.0 * std::clamp (position, 0.0, 1.0) - 1.0;
    return 0.5 + 0.5 * u * std::abs (u);
}

/** A log ("A") pot: 15% of its travel at the middle of the knob, from two straight segments. */
inline double audioTaper (double position) noexcept
{
    constexpr double midpoint = 0.15;
    position = std::clamp (position, 0.0, 1.0);
    return position < 0.5 ? 2.0 * midpoint * position : midpoint + 2.0 * (1.0 - midpoint) * (position - 0.5);
}

inline double cornerHz (double r, double c) noexcept { return 1.0 / (2.0 * pi * r * c); }

//==============================================================================
using Vector3 = std::array<double, 3>;
using Matrix3 = std::array<Vector3, 3>;

inline Matrix3 identity3() noexcept { return { { { 1.0, 0.0, 0.0 }, { 0.0, 1.0, 0.0 }, { 0.0, 0.0, 1.0 } } }; }

inline Vector3 multiply (const Matrix3& m, const Vector3& v) noexcept
{
    Vector3 r {};
    for (size_t i = 0; i < 3; ++i)
        r[i] = m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2];
    return r;
}

inline Matrix3 multiply (const Matrix3& a, const Matrix3& b) noexcept
{
    Matrix3 r {};
    for (size_t i = 0; i < 3; ++i)
        for (size_t j = 0; j < 3; ++j)
            r[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
    return r;
}

inline Matrix3 inverse (const Matrix3& m) noexcept
{
    Matrix3 r {};
    r[0][0] = m[1][1] * m[2][2] - m[1][2] * m[2][1];
    r[0][1] = m[0][2] * m[2][1] - m[0][1] * m[2][2];
    r[0][2] = m[0][1] * m[1][2] - m[0][2] * m[1][1];
    r[1][0] = m[1][2] * m[2][0] - m[1][0] * m[2][2];
    r[1][1] = m[0][0] * m[2][2] - m[0][2] * m[2][0];
    r[1][2] = m[0][2] * m[1][0] - m[0][0] * m[1][2];
    r[2][0] = m[1][0] * m[2][1] - m[1][1] * m[2][0];
    r[2][1] = m[0][1] * m[2][0] - m[0][0] * m[2][1];
    r[2][2] = m[0][0] * m[1][1] - m[0][1] * m[1][0];
    const double det = m[0][0] * r[0][0] + m[0][1] * r[1][0] + m[0][2] * r[2][0];
    for (auto& row : r)
        for (auto& x : row)
            x /= det;
    return r;
}

/** A first-order high-pass (bilinear), for the coupling capacitors. */
struct OnePoleHighPass
{
    double b0 = 1.0, a1 = 0.0, x1 = 0.0, y1 = 0.0;

    void set (double hz, double rate) noexcept
    {
        const double k = std::tan (pi * std::min (hz, 0.45 * rate) / rate);
        b0 = 1.0 / (1.0 + k);
        a1 = (1.0 - k) / (1.0 + k);
    }

    void reset() noexcept { x1 = y1 = 0.0; }

    double process (double x) noexcept
    {
        const double y = b0 * (x - x1) + a1 * y1;
        x1 = x;
        y1 = y;
        return y;
    }
};

/** A linear circuit with three capacitors, x' = A x + B u, by the trapezoidal rule. */
struct LinearStage
{
    Matrix3 ad = identity3();
    Vector3 bd {};

    void design (const Matrix3& a, const Vector3& b, double period) noexcept
    {
        const double h = 0.5 * period;
        Matrix3 minus = identity3(), plus = identity3();
        for (size_t i = 0; i < 3; ++i)
            for (size_t j = 0; j < 3; ++j)
            {
                minus[i][j] -= h * a[i][j];
                plus[i][j] += h * a[i][j];
            }
        const auto m = inverse (minus);
        ad = multiply (m, plus);
        bd = multiply (m, Vector3 { h * b[0], h * b[1], h * b[2] });
    }

    struct State
    {
        Vector3 x {};
        double uPrevious = 0.0;
        void reset() noexcept { x = {}; uPrevious = 0.0; }
    };

    void step (State& s, double u) const noexcept
    {
        const double sum = u + s.uPrevious;
        Vector3 next = multiply (ad, s.x);
        for (size_t i = 0; i < 3; ++i)
            next[i] += bd[i] * sum;
        s.x = next;
        s.uPrevious = u;
    }
};

/** An op-amp's output swing about its bias, on 9 V (the 4558 and the LM308 alike). */
constexpr double opAmpSwing = 3.5;

/** The pedals' level match is wider than the other models': their gain runs from unity (the
    Distortion's lowest Gain, through its darkest Filter) to 60 dB, which the diodes then hold to
    about 0.6 V. */
constexpr double maxLevelMatch = 64.0;   // +-36 dB

/** The Tone setting the level match measures at. The match holds the level as Gain and Drive move,
    but Tone changes it as the pedal's does: a darker setting is quieter, a brighter one louder. */
constexpr double matchedTone = 0.5;

inline double levelMatchFor (double referenceGain) noexcept
{
    return std::clamp (1.0 / std::max (referenceGain, 1e-9), 1.0 / maxLevelMatch, maxLevelMatch);
}

/** Loudness weighting (ITU-R BS.1770's K): a shelf up for the highs, and a high-pass. */
struct LoudnessWeighting
{
    explicit LoudnessWeighting (double rate) noexcept
    {
        {
            const double k = std::tan (pi * 1681.974450955533 / rate), q = 0.7071752369554196;
            const double vh = std::pow (10.0, 3.999843853973347 / 20.0), vb = std::pow (vh, 0.4996667741545416);
            const double a0 = 1.0 + k / q + k * k;
            shelf = { (vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
                      2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
        }
        const double k = std::tan (pi * 38.13547087602444 / rate), q = 0.5003270373238773;
        const double a0 = 1.0 + k / q + k * k;
        highPass = { 1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
    }

    double process (double x) noexcept { return highPass.process (shelf.process (x)); }

private:
    struct Section
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0, z1 = 0.0, z2 = 0.0;
        double process (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };
    Section shelf, highPass;
};

/** What the drive pedals' level match plays: a steady stand-in for a guitar, as one 1 kHz tone
    stands for none of the band the pedals shape so differently. The A strings' 110, 220 and 440 Hz,
    each with harmonics falling as 1/k, up to 2.1 kHz, peaking at -18 dBFS: found to come out as
    loud, through each circuit, as notes, chords and riffs peaking at -12 dBFS do, within about
    2 LU, as they die away. One period, repeated. */
struct GuitarReference
{
    static constexpr double rate = 96000.0;
    static constexpr int period = 873;          // 110 Hz
    static constexpr double peak = 0.12589;     // -18 dBFS

    GuitarReference()
    {
        double highest = 0.0;
        for (int i = 0; i < period; ++i)
        {
            double x = 0.0;
            for (int note : { 1, 2, 4 })
                for (int k = 1; k * note < 20; ++k)
                    x += std::sin (2.0 * pi * note * k * i / period + note) / k;
            samples[(size_t) i] = x;
            highest = std::max (highest, std::abs (x));
        }
        for (auto& x : samples)
            x *= peak / highest;

        // Its own loudness, once the weighting has settled
        LoudnessWeighting weighting (rate);
        for (int i = 0; i < 20 * period; ++i)
        {
            const double y = weighting.process (samples[(size_t) (i % period)]);
            if (i >= 19 * period)
                power += y * y;
        }
    }

    std::array<double, period> samples {};
    double power = 0.0;     // summed over a period, weighted
};

inline const GuitarReference guitar;

/** The gain in loudness of a step (one sample in, one out, at GuitarReference::rate) on the guitar
    reference, over its second period, measured in as many parts as wanted. */
struct GuitarMeasurement
{
    void start() noexcept
    {
        weighting = LoudnessWeighting (GuitarReference::rate);
        at = 0;
        power = 0.0;
    }

    /** Up to maxSteps of it; true when it has finished. */
    template <typename Step>
    bool advance (int maxSteps, Step&& step) noexcept
    {
        for (; maxSteps > 0 && at < 2 * GuitarReference::period; --maxSteps, ++at)
        {
            const double y = weighting.process (step (guitar.samples[(size_t) (at % GuitarReference::period)]));
            if (at >= GuitarReference::period)
                power += y * y;
        }
        return at >= 2 * GuitarReference::period;
    }

    double gain() const noexcept { return std::sqrt (power / guitar.power); }

private:
    LoudnessWeighting weighting { GuitarReference::rate };
    int at = 0;
    double power = 0.0;
};

/** The reference samples of a level match that a pedal runs in a block. */
inline int stepsPerBlock (int numSamples) noexcept { return std::max (384, 3 * numSamples); }
}

//==============================================================================
/**
    Overdrive: the classic op-amp overdrive pedal, with its clipping diodes in the op-amp's feedback.
    The gain leg (Rg, Cg to the bias) takes the input high-passed at about 720 Hz as a current, and
    the feedback network (R, the Drive pot, C and the diodes) turns it into the voltage the op-amp
    adds to its input:

        Cf dv/dt = i_g - v / Rf - I_D (v),        out = in + v

    so the clean signal always passes, with the clipped mids and highs on top. Then the pedal's
    active tone stage, and its output coupling (the DC blocker). Two variants, from the circuits:

    - Symmetric: one silicon diode each way, a 51 pF feedback cap, Drive 51k + 500k (A).
    - Asymmetric: one diode one way and two in series the other, no feedback cap, Drive 33k + 1M (B),
      and an 88 Hz high-pass before the clipping, for a tighter bass.

    The 4558's bandwidth (3 MHz) is in the feedback as the cap it equals: 1 / (2 pi GBW Rg), and in
    the tone stage 1 / (2 pi GBW Rw).
*/
struct OverdriveControls
{
    int variant = 0;          // 0 Symmetric, 1 Asymmetric
    double gain = 0.5;        // 0-1: the Drive pot's rotation
    double tone = 0.5;        // 0-1: dark to bright
    double driveDb = 0.0;
    double levelDb = 0.0;     // the pedal's Level: a flat gain after the level match
};

template <int factor>
class OverdriveModel
{
public:
    static constexpr double gbwHz = 3.0e6;   // 4558

    static constexpr double bandwidthCap (double r) noexcept { return 1.0 / (2.0 * pi * gbwHz * r); }

    struct Circuit
    {
        double inputR1, inputC1;   // the input buffer's coupling
        double inputR2, inputC2;   // the coupling into the op-amp
        double rg, cg;             // gain leg, - input to the bias
        double rf, drivePot;       // feedback: fixed resistor + the Drive pot as a variable resistor
        bool driveIsAudioTaper;
        double cf;                 // feedback cap
        int forward, reverse;      // diodes in series, each way (forward: output above the - input)
        double rin, rShunt, cp;    // the tone stage's input low-pass (rShunt 0 if none)
        double tonePot;
        bool toneIsWTaper;
        double rw, cw;             // tone pot's wiper to ground
        double rfb, cfb;           // tone op-amp's feedback

        double feedbackCap() const noexcept { return cf + bandwidthCap (rg); }
        double toneFeedbackCap() const noexcept { return cfb + bandwidthCap (rw); }
        double inputHz1() const noexcept { return Pedal::cornerHz (inputR1, inputC1); }
        double inputHz2() const noexcept { return Pedal::cornerHz (inputR2, inputC2); }

        /** The feedback resistance at a Gain setting. */
        double feedbackR (double setting) const noexcept
        {
            setting = std::clamp (setting, 0.0, 1.0);
            return rf + drivePot * (driveIsAudioTaper ? Pedal::audioTaper (setting) : setting);
        }

        /** The tone pot's wiper, as a share of the way from the input low-pass's end (darkest) to
            the op-amp's - input end (brightest). */
        double wiper (double setting) const noexcept
        {
            setting = std::clamp (setting, 0.0, 1.0);
            return toneIsWTaper ? Pedal::wTaper (setting) : setting;
        }
    };

    /** The input buffer: an emitter follower, 510k bias, beta 200 into 10k || 10k, from 20 nF through 1k. */
    static constexpr Circuit symmetric {
        1.0e3 + 1.0 / (1.0 / 510.0e3 + 1.0 / (200.0 * 5.0e3)), 0.02e-6,
        10.0e3, 1.0e-6,
        4.7e3, 0.047e-6,
        51.0e3, 500.0e3, true,
        51.0e-12,
        1, 1,
        1.0e3, 10.0e3, 0.22e-6,
        20.0e3, true,   // "20KG": the same S-curve as a W taper
        220.0, 0.22e-6,
        1.0e3, 0.0 };

    /** R1 10k, C1 47 nF into the follower (470k bias, beta 200 into R3 10k || R4 100k), then C2 18 nF into R4 100k. */
    static constexpr Circuit asymmetric {
        10.0e3 + 1.0 / (1.0 / 470.0e3 + 1.0 / (200.0 / (1.0 / 10.0e3 + 1.0 / 100.0e3))), 0.047e-6,
        100.0e3, 0.018e-6,
        4.7e3, 0.047e-6,
        33.0e3, 1.0e6, false,
        0.0,
        2, 1,
        10.0e3, 0.0, 0.018e-6,
        20.0e3, true,
        470.0, 0.027e-6,
        10.0e3, 0.01e-6 };

    static const Circuit& circuitFor (int variant) noexcept { return variant == 1 ? asymmetric : symmetric; }

    /** The tone stage's state equations, with x = (the low-pass's node, the wiper cap, the feedback cap). */
    static void toneStateSpace (const Circuit& k, double wiperShare, Pedal::Matrix3& a, Pedal::Vector3& b) noexcept
    {
        constexpr double rMin = 1.0;   // the pot's end resistance
        const double ga = 1.0 / std::max (wiperShare * k.tonePot, rMin);
        const double gb = 1.0 / std::max ((1.0 - wiperShare) * k.tonePot, rMin);
        const double gw = 1.0 / k.rw;
        const double share = gw / (ga + gb + gw);
        const double gShunt = k.rShunt > 0.0 ? 1.0 / k.rShunt : 0.0;
        const double cfb = k.toneFeedbackCap();

        a = { { { (-1.0 / k.rin - gShunt - ga * share) / k.cp, ga * share / k.cp, 0.0 },
                { (ga + gb) * share / k.cw, -(ga + gb) * share / k.cw, 0.0 },
                { gb * share / cfb, -gb * share / cfb, -1.0 / (k.rfb * cfb) } } };
        b = { 1.0 / (k.rin * k.cp), 0.0, 0.0 };
    }

    /** Everything that a control change or the rate sets, shared by the channels. */
    struct Coefficients
    {
        double period = 1.0 / 384000.0;
        double gainLeg = 0.0;      // T / Cg
        double feedback = 0.0;     // T / Cf
        double conductance = 0.0;  // 1 / Rf
        double rg = 4.7e3;
        int forward = 1, reverse = 1;
        Pedal::LinearStage tone;

        void setRate (const Circuit& k, double fastRate) noexcept
        {
            period = 1.0 / fastRate;
            gainLeg = period / k.cg;
            feedback = period / k.feedbackCap();
            rg = k.rg;
            forward = k.forward;
            reverse = k.reverse;
        }

        void setGain (const Circuit& k, double setting) noexcept { setFeedbackR (k.feedbackR (setting)); }
        void setFeedbackR (double ohms) noexcept { conductance = 1.0 / ohms; }

        void setTone (const Circuit& k, double setting) noexcept
        {
            Pedal::Matrix3 a;
            Pedal::Vector3 b;
            toneStateSpace (k, k.wiper (setting), a, b);
            tone.design (a, b, period);
        }
    };

    /** One channel's circuit state, at the oversampled rate. */
    struct State
    {
        double gainLegCap = 0.0, gainLegCurrent = 0.0;
        double feedbackVoltage = 0.0, feedbackRate = 0.0;   // v and dv/dt x Cf
        Pedal::LinearStage::State tone;

        void reset() noexcept
        {
            gainLegCap = gainLegCurrent = feedbackVoltage = feedbackRate = 0.0;
            tone.reset();
        }

        /** One oversampled step: the input (volts, past the input couplings) to the pedal's output. */
        double step (double in, const Coefficients& k) noexcept
        {
            using namespace Pedal;
            // The gain leg: Cg charged through Rg from the - input, which follows the input
            const double tg = k.gainLeg;
            const double cap = (gainLegCap + tg * ((1.0 - theta) * gainLegCurrent + theta * in / k.rg)) / (1.0 + tg * theta / k.rg);
            const double current = (in - cap) / k.rg;
            gainLegCap = cap;
            gainLegCurrent = current;

            // The feedback: Cf dv/dt = i_g - v / Rf - I_D (v), theta method, v the one unknown
            const double tf = k.feedback;
            const double c = feedbackVoltage + tf * ((1.0 - theta) * feedbackRate + theta * current);
            const double v = solveDiodes (1.0 + tf * theta * k.conductance, tf * theta, c, k.forward, k.reverse, feedbackVoltage);
            feedbackRate = (v - feedbackVoltage - tf * (1.0 - theta) * feedbackRate) / (tf * theta);   // from the step's own equation
            feedbackVoltage = v;

            const double gainStage = softLimit (in + v, opAmpSwing, 0.8);

            k.tone.step (tone, gainStage);
            const double out = tone.x[0] + tone.x[2];   // the tone op-amp's output: its + input plus the feedback's voltage

            if (! std::isfinite (out))
            {
                reset();
                return 0.0;
            }
            return softLimit (out, opAmpSwing, 0.8);
        }
    };

    /** The guitar reference's gain in loudness, through the whole pedal, with Tone at
        Pedal::matchedTone. */
    class Reference
    {
    public:
        static bool isSame (const OverdriveControls& a, const OverdriveControls& b) noexcept
        {
            return a.variant == b.variant && ! moved (a.driveDb, b.driveDb) && ! moved (a.gain, b.gain);
        }

        void start (const OverdriveControls& c) noexcept
        {
            const auto& k = circuitFor (std::clamp (c.variant, 0, 1));
            coefficients.setRate (k, Pedal::GuitarReference::rate);
            coefficients.setGain (k, c.gain);
            coefficients.setTone (k, Pedal::matchedTone);
            input1 = input2 = {};
            input1.set (k.inputHz1(), Pedal::GuitarReference::rate);
            input2.set (k.inputHz2(), Pedal::GuitarReference::rate);
            drive = gainFor (c.driveDb) * Pedal::voltsAtFullScale;
            state = {};
            guitar.start();
        }

        bool advance (int maxSteps) noexcept
        {
            return guitar.advance (maxSteps, [this] (double x)
            {
                return state.step (input2.process (input1.process (drive * x)), coefficients) / Pedal::voltsAtFullScale;
            });
        }

        double gain() const noexcept { return guitar.gain(); }

    private:
        Pedal::GuitarMeasurement guitar;
        Coefficients coefficients;
        Pedal::OnePoleHighPass input1, input2;
        State state;
        double drive = 1.0;
    };

    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate;
        smoothing = smoothingFor (0.02, sampleRate);
        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        match.forget();
        reset();
        updateLevelMatch (match.allSteps);
        appear.snap();
    }

    /** Starts afresh. On the audio thread too, so the level match made for these controls is kept;
        when there isn't one it's measured over the next blocks, and the sound fades in at it. */
    void reset()
    {
        const bool matchKept = match.isFor (target);
        if (! matchKept)
            match.forget();
        appear.target = matchKept ? 1.0 : 0.0;
        appear.snap();
        applyTargets();
        goTo (target);
        levelMatch.snap();
        level.snap();
        drive.snap();
        gain.snap();
        tone.snap();
        activeVariant = wantedVariant;
        setUpCircuit();
        for (auto& ch : channels)
        {
            ch.os.reset();
            ch.state.reset();
            ch.input1.reset();
            ch.input2.reset();
            ch.dc.reset();
        }
    }

    void setControls (const OverdriveControls& c) noexcept { target = c; }
    const OverdriveControls& controls() const noexcept { return target; }

    /** The reference's gain at these controls (see Reference). */
    double referenceGainFor (const OverdriveControls& c) const noexcept
    {
        Reference r;
        r.start (c);
        r.advance (match.allSteps);
        return r.gain();
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        applyTargets();
        updateLevelMatch (Pedal::stepsPerBlock (numSamples));
        if (wantedVariant != activeVariant)
        {
            activeVariant = wantedVariant;
            setUpCircuit();
        }

        const int count = std::min (numChannels, (int) channels.size());
        for (int n = 0; n < numSamples; ++n)
        {
            drive.step (smoothing);
            levelMatch.step (smoothing);
            appear.step (smoothing);
            level.step (smoothing);
            if (gain.moving())
            {
                gain.step (smoothing);
                coefficients.setFeedbackR (std::exp (gain.current));
            }
            if (tone.moving())
            {
                tone.step (smoothing);
                coefficients.setTone (circuitFor (activeVariant), tone.current);
            }
            const double in = std::exp (drive.current) * Pedal::voltsAtFullScale;
            const double out = appear.current * std::exp (levelMatch.current) * level.current / Pedal::voltsAtFullScale;

            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                const double x = std::clamp (in * finiteOrZero (data[c][n]), -Pedal::inputLimit, Pedal::inputLimit);
                double fast[factor];
                ch.os.up (ch.input2.process (ch.input1.process (x)), fast);
                for (auto& v : fast)
                    v = ch.state.step (v, coefficients);
                data[c][n] = (float) (ch.dc.process (ch.os.down (fast)) * out);
            }
        }
    }

private:
    struct Channel
    {
        Oversampler<factor> os;
        Pedal::OnePoleHighPass input1, input2;
        State state;
        Biquad dc;
    };

    void setUpCircuit() noexcept
    {
        const auto& k = circuitFor (activeVariant);
        coefficients.setRate (k, factor * sampleRate);
        coefficients.setFeedbackR (std::exp (gain.current));
        coefficients.setTone (k, tone.current);
        for (auto& ch : channels)
        {
            ch.input1.set (k.inputHz1(), sampleRate);
            ch.input2.set (k.inputHz2(), sampleRate);
            setDcBlocker (ch.dc, sampleRate);
        }
    }

    void applyTargets() noexcept
    {
        tone.target = std::clamp (target.tone, 0.0, 1.0);
        level.target = gainFor (target.levelDb);
    }

    /** What the level match depends on: to these controls, once it's been measured for them. */
    void goTo (const OverdriveControls& c) noexcept
    {
        wantedVariant = std::clamp (c.variant, 0, 1);
        drive.target = std::log (gainFor (c.driveDb));
        gain.target = std::log (circuitFor (wantedVariant).feedbackR (std::clamp (c.gain, 0.0, 1.0)));
    }

    void updateLevelMatch (int maxSteps) noexcept
    {
        if (! match.update (target, maxSteps))
            return;
        goTo (match.controls());
        levelMatch.target = std::log (Pedal::levelMatchFor (match.gain()));
        if (appear.target < 1.0)   // the first since a reset, from silence
        {
            appear.target = 1.0;
            drive.snap();
            levelMatch.snap();
        }
    }

    OverdriveControls target;
    SpreadLevelMatch<OverdriveControls, Reference> match;
    int activeVariant = 0, wantedVariant = 0;
    Smoothed tone, level;
    Smoothed drive, gain, levelMatch;   // natural logs, so as one rises the other falls as much, all the way.
                                        // gain: of the feedback resistance, which the pot sets
    Smoothed appear;   // 0 until there's a level match, then 1
    Coefficients coefficients;
    std::vector<Channel> channels;
    double sampleRate = 48000.0, smoothing = 0.0;
};

using Overdrive = OverdriveModel<oversampling>;

//==============================================================================
/**
    Distortion: the classic LM308 distortion pedal. The op-amp's gain reaches 67 dB, but the LM308
    is slow, so its bandwidth and slew rate are much of the sound: a single-pole op-amp whose input
    stage saturates,

        dv_o/dt = SR tanh (w_t (v+ - v-) / SR),

    linear with unity-gain bandwidth w_t for small errors and slew-limited at +-SR, its output
    stopping at the rails. Then 1k and 4.7 uF into two silicon diodes to ground (hard clipping),
    and the Filter: a pot and 1.5k into 3.3 nF, which loads the diodes' node, so they're solved
    together. Then the JFET follower's and the output's couplings.

    The Filter knob darkens clockwise; here tone turns it round, so higher is brighter; the knob
    (SaturationNode's Filter) turns it back.
*/
struct DistortionControls
{
    double gain = 0.5;    // 0-1: the Distortion pot's rotation
    double tone = 0.5;    // 0-1: dark to bright (the Filter pot turned round)
    double driveDb = 0.0;
    double levelDb = 0.0; // the pedal's Volume: a flat gain after the level match
};

template <int factor>
class DistortionModel
{
public:
    // Input: C3 22n into R4 2.2M || R5 2.2M
    static constexpr double inputHz = 1.0 / (2.0 * pi * 1.1e6 * 22.0e-9);

    // LM308, compensated by C10 33 pF: about 1 MHz and 0.3 V/us at 30 pF, scaled by 30 / 33
    static constexpr double gbwHz = 1.0e6 * 30.0 / 33.0;
    static constexpr double slewRate = 0.3e6 * 30.0 / 33.0;   // V/s

    // Feedback and gain leg
    static constexpr double distortionPot = 100.0e3, c5 = 100.0e-12;
    static constexpr double r7 = 560.0, c6 = 4.7e-6, r8 = 47.0, c7 = 2.2e-6;
    static constexpr double minimumFeedbackR = 10.0;   // the pot's end resistance

    // Clipping and Filter
    static constexpr double r9 = 1.0e3, c11 = 4.7e-6;
    static constexpr double filterPot = 100.0e3, r10 = 1.5e3, c12 = 3.3e-9;

    // Output: C13 22n into R11 1M (the JFET's gate), and C14 1u into R13 10k || Volume 100k
    static constexpr double outputHz1 = 1.0 / (2.0 * pi * 1.0e6 * 22.0e-9);
    static constexpr double outputHz2 = 1.0 / (2.0 * pi * (1.0 / (1.0 / 10.0e3 + 1.0 / 100.0e3)) * 1.0e-6);

    static double feedbackR (double setting) noexcept
    {
        return std::max (minimumFeedbackR, distortionPot * Pedal::audioTaper (setting));
    }

    static double filterR (double setting) noexcept
    {
        return r10 + filterPot * Pedal::audioTaper (1.0 - std::clamp (setting, 0.0, 1.0));
    }

    /** The feedback network's state equations, z = (C5, C6, C7), driven by the op-amp's output:
        z' = A z + b v_o, with v- = v_o - z0. */
    static void feedbackStateSpace (double rd, Pedal::Matrix3& a, Pedal::Vector3& b) noexcept
    {
        a = { { { -(1.0 / r7 + 1.0 / r8 + 1.0 / rd) / c5, -1.0 / (r7 * c5), -1.0 / (r8 * c5) },
                { -1.0 / (r7 * c6), -1.0 / (r7 * c6), 0.0 },
                { -1.0 / (r8 * c7), 0.0, -1.0 / (r8 * c7) } } };
        b = { (1.0 / r7 + 1.0 / r8) / c5, 1.0 / (r7 * c6), 1.0 / (r8 * c7) };
    }

    struct Coefficients
    {
        double period = 1.0 / 384000.0;
        // The feedback network by the theta method: z_new = P z + q v_o + k v_o,new
        Pedal::Matrix3 p = Pedal::identity3();
        Pedal::Vector3 q {}, k {};
        // Clipping and Filter, as companion resistances
        double couplingR = r9, filterSeriesR = 1.0e5;
        double tc11 = 0.0, tc12 = 0.0, rFilter = 1.0e5;

        void setRate (double fastRate) noexcept
        {
            period = 1.0 / fastRate;
            tc11 = period / c11;
            tc12 = period / c12;
            couplingR = r9 + theta() * tc11;
        }

        static constexpr double theta() noexcept { return Pedal::theta; }

        void setGain (double setting) noexcept { setFeedbackR (feedbackR (setting)); }

        void setFeedbackR (double ohms) noexcept
        {
            Pedal::Matrix3 a;
            Pedal::Vector3 b;
            feedbackStateSpace (ohms, a, b);
            const double t = period, th = theta();
            Pedal::Matrix3 minus = Pedal::identity3(), plus = Pedal::identity3();
            for (size_t i = 0; i < 3; ++i)
                for (size_t j = 0; j < 3; ++j)
                {
                    minus[i][j] -= th * t * a[i][j];
                    plus[i][j] += (1.0 - th) * t * a[i][j];
                }
            const auto m = Pedal::inverse (minus);
            p = Pedal::multiply (m, plus);
            q = Pedal::multiply (m, Pedal::Vector3 { (1.0 - th) * t * b[0], (1.0 - th) * t * b[1], (1.0 - th) * t * b[2] });
            k = Pedal::multiply (m, Pedal::Vector3 { th * t * b[0], th * t * b[1], th * t * b[2] });
        }

        void setTone (double setting) noexcept
        {
            rFilter = filterR (setting);
            filterSeriesR = rFilter + theta() * tc12;
        }
    };

    struct State
    {
        double vo = 0.0, rate = 0.0;           // the op-amp's output and dv_o/dt
        Pedal::Vector3 z {};                   // C5, C6, C7
        double coupling = 0.0, couplingCurrent = 0.0;   // C11
        double filter = 0.0, filterCurrent = 0.0;       // C12
        double diodes = 0.0;

        void reset() noexcept
        {
            vo = rate = coupling = couplingCurrent = filter = filterCurrent = diodes = 0.0;
            z = {};
        }

        /** The op-amp's dv_o/dt for an output v and input error e, stopping at the rails: the rate
            toward a rail falls to 0 at it, smoothly, and away from it is free. */
        static double slew (double e, double v, double& slope, double& railSlope) noexcept
        {
            const double a = e * (2.0 * pi * gbwHz) / slewRate;
            const double t = std::tanh (a);
            const double g = slewRate * t;
            slope = (2.0 * pi * gbwHz) * (1.0 - t * t);   // d g / d e

            const double toward = g >= 0.0 ? v : -v;
            if (toward <= 0.0)
            {
                railSlope = 0.0;
                return g;
            }
            const double r = std::min (toward / Pedal::opAmpSwing, 1.0);
            const double r2 = r * r, r4 = r2 * r2;
            const double share = 1.0 - r4 * r4;
            // d share / d v, signed by the direction toward the rail
            railSlope = g * (-8.0 * r4 * r2 * r / Pedal::opAmpSwing) * (g >= 0.0 ? 1.0 : -1.0);
            slope *= share;
            return g * share;
        }

        double step (double in, const Coefficients& k) noexcept
        {
            using namespace Pedal;
            const double th = Coefficients::theta(), t = k.period;

            // The feedback network's prediction: z_new = zp + k v_o,new, so v- = (1 - k0) v_o,new - zp0
            Vector3 zp = multiply (k.p, z);
            for (size_t i = 0; i < 3; ++i)
                zp[i] += k.q[i] * vo;
            const double follow = 1.0 - k.k[0];

            // v_o,new = v_o + T ((1 - theta) rate + theta g(v_o,new)); the residual rises with v_o,new
            const double base = vo + t * (1.0 - th) * rate;
            auto residual = [&] (double v, double& derivative)
            {
                double slope, railSlope;
                const double g = slew (in - (follow * v - zp[0]), v, slope, railSlope);
                derivative = 1.0 + t * th * (slope * follow - railSlope);
                return v - base - t * th * g;
            };

            double low = -opAmpSwing, high = opAmpSwing, d;
            double v;
            bool solved = false;
            if (residual (low, d) >= 0.0)
                v = low;
            else if (residual (high, d) <= 0.0)
                v = high;
            else
            {
                solved = true;
                v = std::clamp (vo, low, high);
                for (int i = 0; i < 50; ++i)
                {
                    const double r = residual (v, d);
                    const double step = r / std::max (d, 1e-12);
                    if (std::abs (step) < 1e-10)
                    {
                        v -= step;
                        break;
                    }
                    if (r > 0.0) high = v; else low = v;
                    v -= step;
                    if (! (v >= low && v <= high))
                        v = 0.5 * (low + high);
                }
            }

            if (solved)
                rate = (v - base) / (t * th);   // from the step's own equation
            else
            {
                double slope, railSlope;
                rate = slew (in - (follow * v - zp[0]), v, slope, railSlope);
            }
            for (size_t i = 0; i < 3; ++i)
                z[i] = zp[i] + k.k[i] * v;
            vo = v;

            // Clipping and Filter: C11 and C12 as companions (a voltage behind a resistance), the
            // diodes' node the one unknown
            const double couplingSource = coupling + k.tc11 * (1.0 - th) * couplingCurrent;   // C11's voltage, less the new current's share
            const double filterSource = filter + k.tc12 * (1.0 - th) * filterCurrent;
            const double g1 = 1.0 / k.couplingR, g2 = 1.0 / k.filterSeriesR;
            const double node = solveDiodes (g1 + g2, 1.0, (vo - couplingSource) * g1 + filterSource * g2, 1, 1, diodes);
            couplingCurrent = (vo - couplingSource - node) * g1;
            filterCurrent = (node - filterSource) * g2;
            coupling = couplingSource + k.tc11 * th * couplingCurrent;
            filter = filterSource + k.tc12 * th * filterCurrent;
            diodes = node;

            if (! std::isfinite (filter) || ! std::isfinite (vo))
            {
                reset();
                return 0.0;
            }
            return filter;
        }
    };

    /** The guitar reference's gain in loudness, through the whole pedal, with Tone at
        Pedal::matchedTone. */
    class Reference
    {
    public:
        static bool isSame (const DistortionControls& a, const DistortionControls& b) noexcept
        {
            return ! moved (a.driveDb, b.driveDb) && ! moved (a.gain, b.gain);
        }

        void start (const DistortionControls& c) noexcept
        {
            coefficients.setRate (Pedal::GuitarReference::rate);
            coefficients.setGain (c.gain);
            coefficients.setTone (Pedal::matchedTone);
            input = output1 = output2 = {};
            input.set (inputHz, Pedal::GuitarReference::rate);
            output1.set (outputHz1, Pedal::GuitarReference::rate);
            output2.set (outputHz2, Pedal::GuitarReference::rate);
            drive = gainFor (c.driveDb) * Pedal::voltsAtFullScale;
            state = {};
            guitar.start();
        }

        bool advance (int maxSteps) noexcept
        {
            return guitar.advance (maxSteps, [this] (double x)
            {
                return output2.process (output1.process (state.step (input.process (drive * x), coefficients))) / Pedal::voltsAtFullScale;
            });
        }

        double gain() const noexcept { return guitar.gain(); }

    private:
        Pedal::GuitarMeasurement guitar;
        Coefficients coefficients;
        Pedal::OnePoleHighPass input, output1, output2;
        State state;
        double drive = 1.0;
    };

    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate;
        smoothing = smoothingFor (0.02, sampleRate);
        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        for (auto& ch : channels)
        {
            ch.input.set (inputHz, sampleRate);
            ch.output1.set (outputHz1, sampleRate);
            ch.output2.set (outputHz2, sampleRate);
        }
        match.forget();
        reset();
        updateLevelMatch (match.allSteps);
        appear.snap();
    }

    /** Starts afresh. On the audio thread too, so the level match made for these controls is kept;
        when there isn't one it's measured over the next blocks, and the sound fades in at it. */
    void reset()
    {
        const bool matchKept = match.isFor (target);
        if (! matchKept)
            match.forget();
        appear.target = matchKept ? 1.0 : 0.0;
        appear.snap();
        applyTargets();
        goTo (target);
        levelMatch.snap();
        level.snap();
        drive.snap();
        gain.snap();
        tone.snap();
        coefficients.setRate (factor * sampleRate);
        coefficients.setFeedbackR (std::exp (gain.current));
        coefficients.setTone (tone.current);
        for (auto& ch : channels)
        {
            ch.os.reset();
            ch.state.reset();
            ch.input.reset();
            ch.output1.reset();
            ch.output2.reset();
        }
    }

    void setControls (const DistortionControls& c) noexcept { target = c; }
    const DistortionControls& controls() const noexcept { return target; }

    /** The reference's gain at these controls (see Reference). */
    double referenceGainFor (const DistortionControls& c) const noexcept
    {
        Reference r;
        r.start (c);
        r.advance (match.allSteps);
        return r.gain();
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        applyTargets();
        updateLevelMatch (Pedal::stepsPerBlock (numSamples));
        const int count = std::min (numChannels, (int) channels.size());

        for (int n = 0; n < numSamples; ++n)
        {
            drive.step (smoothing);
            levelMatch.step (smoothing);
            appear.step (smoothing);
            level.step (smoothing);
            if (gain.moving())
            {
                gain.step (smoothing);
                coefficients.setFeedbackR (std::exp (gain.current));
            }
            if (tone.moving())
            {
                tone.step (smoothing);
                coefficients.setTone (tone.current);
            }
            const double in = std::exp (drive.current) * Pedal::voltsAtFullScale;
            const double out = appear.current * std::exp (levelMatch.current) * level.current / Pedal::voltsAtFullScale;

            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                const double x = std::clamp (in * finiteOrZero (data[c][n]), -Pedal::inputLimit, Pedal::inputLimit);
                double fast[factor];
                ch.os.up (ch.input.process (x), fast);
                for (auto& v : fast)
                    v = ch.state.step (v, coefficients);
                data[c][n] = (float) (ch.output2.process (ch.output1.process (ch.os.down (fast))) * out);
            }
        }
    }

private:
    struct Channel
    {
        Oversampler<factor> os;
        Pedal::OnePoleHighPass input, output1, output2;
        State state;
    };

    void applyTargets() noexcept
    {
        tone.target = std::clamp (target.tone, 0.0, 1.0);
        level.target = gainFor (target.levelDb);
    }

    /** What the level match depends on: to these controls, once it's been measured for them. */
    void goTo (const DistortionControls& c) noexcept
    {
        drive.target = std::log (gainFor (c.driveDb));
        gain.target = std::log (feedbackR (std::clamp (c.gain, 0.0, 1.0)));
    }

    void updateLevelMatch (int maxSteps) noexcept
    {
        if (! match.update (target, maxSteps))
            return;
        goTo (match.controls());
        levelMatch.target = std::log (Pedal::levelMatchFor (match.gain()));
        if (appear.target < 1.0)   // the first since a reset, from silence
        {
            appear.target = 1.0;
            drive.snap();
            levelMatch.snap();
        }
    }

    DistortionControls target;
    SpreadLevelMatch<DistortionControls, Reference> match;
    Smoothed tone, level;
    Smoothed drive, gain, levelMatch;   // natural logs, so as one rises the other falls as much, all the way.
                                        // gain: of the feedback resistance, which the pot sets
    Smoothed appear;   // 0 until there's a level match, then 1
    Coefficients coefficients;
    std::vector<Channel> channels;
    double sampleRate = 48000.0, smoothing = 0.0;
};

using Distortion = DistortionModel<oversampling>;

//==============================================================================
/** For the editor's picture: cycles cycles of a sine at hz, peaking at db dBFS, through process
    (called with a mono block to process in place) once it has settled: {in, out}, points values
    each, the input starting at its upward zero crossing and the output where its fundamental
    does, so the shape shows whatever the circuit's filters do to the phase. */
template <typename Process>
std::array<std::vector<float>, 2> previewCycle (Process&& process, double rate, double hz, double db, int points, int cycles = 1)
{
    const double amplitude = std::pow (10.0, db / 20.0), period = rate / hz;
    const int length = (int) std::lround (0.3 * rate);
    std::vector<float> buffer ((size_t) length);
    for (int n = 0; n < length; ++n)
        buffer[(size_t) n] = (float) (amplitude * std::sin (2.0 * pi * hz * n / rate));
    constexpr int block = 256;
    for (int start = 0; start < length; start += block)
        process (buffer.data() + start, std::min (block, length - start));

    // The output's fundamental over its last two cycles: where its phase is 0
    const int window = (int) std::lround (2.0 * period);
    const int first = length - window - (int) std::ceil (period) - 2;
    double re = 0.0, im = 0.0;
    for (int n = first; n < first + window; ++n)
    {
        const double w = 2.0 * pi * hz * n / rate;
        re += buffer[(size_t) n] * std::cos (w);
        im += buffer[(size_t) n] * std::sin (w);
    }
    // The fundamental goes as sin (w + phase), w counted from sample 0; it crosses upward where
    // w = -phase (mod 2 pi): the last such sample that leaves room for the cycles shown
    const double phase = std::atan2 (re, im);
    const double crossing = -phase / (2.0 * pi) * period;
    const double span = cycles * period;
    const double start = crossing + std::floor ((length - 2 - span - crossing) / period) * period;

    std::array<std::vector<float>, 2> cycle { std::vector<float> ((size_t) points), std::vector<float> ((size_t) points) };
    for (int i = 0; i < points; ++i)
    {
        const double t = (double) i / (double) (points - 1);
        cycle[0][(size_t) i] = (float) (amplitude * std::sin (2.0 * pi * cycles * t));
        const double at = start + t * span;
        const auto n = (size_t) at;
        const double frac = at - (double) n;
        cycle[1][(size_t) i] = (float) (buffer[n] + frac * (buffer[std::min (n + 1, buffer.size() - 1)] - buffer[n]));
    }
    return cycle;
}
}
