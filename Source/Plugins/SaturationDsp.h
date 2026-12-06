/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham

   The modifications for Curve are licensed to you solely under the terms of the
   AGPLv3 license terms.

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

//==============================================================================
/**
    The Saturation node's processing: three saturation models, each following an established
    open-source design, reimplemented here (see docs/saturation-design.md):

    - Tape: magnetic hysteresis (Jiles-Atherton) as in Jatin Chowdhury's analog tape model
      (DAFx 2019), then the playback head's losses and head bump.
    - Transformer: a saturable magnetizing inductance driven through the source's resistance: the
      lows saturate first, as the core's flux is the integral of the voltage.
    - Tube: the waveshaper chain of Airwindows Tube2 (Chris Johnson).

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
    (by 7-13 dB at -3 dBFS and Drive +12 on Tube). Instead, each model keeps a reference sine
    (1 kHz at -12 dBFS) at the same level: it runs its own nonlinearity on the reference whenever a
    control changes, and divides by the gain it measures. Bounded to +-12 dB.
*/
constexpr double referenceAmplitude = 0.25;
constexpr double referenceHz = 1000.0;
constexpr double maxLevelMatch = 4.0;

/** The rate the reference runs at, whatever the host's: 8x 48 kHz. The models are close to
    rate-independent, and a fixed rate keeps the cost of a control change (it runs on the audio
    thread) from growing with the sample rate. */
constexpr double referenceRate = 384000.0;

/** The RMS gain of step (one sample in, one out, at rate) on the reference sine, over its 3rd and
    4th cycles. */
template <typename Step>
double referenceGain (double rate, Step&& step) noexcept
{
    const int perCycle = std::max (8, (int) std::lround (rate / referenceHz));
    double in = 0.0, out = 0.0;
    for (int i = 0; i < 4 * perCycle; ++i)
    {
        const double x = referenceAmplitude * std::sin (2.0 * pi * (double) i / (double) perCycle);
        const double y = step (x);
        if (i >= 2 * perCycle)
        {
            in += x * x;
            out += y * y;
        }
    }
    return std::sqrt (out / std::max (in, 1e-30));
}

/** Whether a control has moved since the level match was computed. */
inline bool moved (double a, double b) noexcept { return std::abs (a - b) > 1e-9; }

inline double levelMatchFor (double gain) noexcept
{
    return std::clamp (1.0 / std::max (gain, 1e-9), 1.0 / maxLevelMatch, maxLevelMatch);
}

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

/** The minimum-phase FIR (taps long) whose magnitude follows magnitude(hz), by the real cepstrum. */
template <typename Magnitude>
std::vector<double> minimumPhaseFir (int taps, double sampleRate, Magnitude magnitude)
{
    constexpr size_t size = 8192;
    std::vector<std::complex<double>> a (size);

    for (size_t k = 0; k <= size / 2; ++k)
    {
        const double hz = (double) k * sampleRate / (double) size;
        a[k] = std::log (std::max (std::abs (magnitude (hz)), 1e-6));
        if (k > 0 && k < size / 2)
            a[size - k] = a[k];
    }

    // The real cepstrum, folded onto its causal half
    fft (a, true);
    for (size_t n = 0; n < size; ++n)
    {
        const double c = a[n].real() / (double) size;
        a[n] = (n == 0 || n == size / 2) ? c : (n < size / 2 ? 2.0 * c : 0.0);
    }

    fft (a, false);
    for (auto& v : a)
        v = std::exp (v);
    fft (a, true);

    std::vector<double> h ((size_t) taps);
    for (size_t n = 0; n < h.size(); ++n)
        h[n] = a[n].real() / (double) size;
    return h;
}

//==============================================================================
/**
    Tape: Jiles-Atherton hysteresis, as in Chowdhury's tape model, oversampled. Then the
    playback head's spacing, thickness and gap losses (a minimum-phase FIR) and its head bump.
*/
struct TapeControls
{
    double saturation = 0.5;   // 0-1
    double bias = 0.5;         // 0-1
    int speed = 1;             // 0: 7.5 ips, 1: 15 ips, 2: 30 ips
    double driveDb = 0.0;
};

template <int factor>
class TapeModel
{
public:
    static constexpr double speedsIps[3] = { 7.5, 15.0, 30.0 };

    // Head geometry, fixed (docs/saturation-design.md)
    static constexpr double spacingMetres = 0.5e-6;
    static constexpr double thicknessMetres = 1.0e-6;
    static constexpr double gapMetres = 2.0e-6;
    static constexpr double bumpLengthMetres = 5.0e-3;   // 500 x a 10 µm gap, in the head bump's formula

    // Hysteresis
    static constexpr double pinning = 0.47875;          // k
    static constexpr double coupling = 1.6e-3;          // alpha
    static constexpr double fieldLimit = 8.0;           // H is clipped here, for the solver's stability
    static constexpr double magnetizationLimit = 20.0;  // beyond it (or NaN) the state resets

    /** The head's losses at hz, signed (the gap loss has lobes). */
    static double headLoss (double hz, double ips) noexcept
    {
        const double k = 2.0 * pi * hz / (ips * 0.0254);
        double h = std::exp (-k * spacingMetres);
        const double kt = k * thicknessMetres;
        h *= kt < 1e-9 ? 1.0 : (1.0 - std::exp (-kt)) / kt;
        const double kg = 0.5 * k * gapMetres;
        h *= kg < 1e-9 ? 1.0 : std::sin (kg) / kg;
        return h;
    }

    static double bumpHz (double ips) noexcept { return ips * 0.0254 / bumpLengthMetres; }

    static double bumpGain (double ips) noexcept
    {
        const double hz = bumpHz (ips);
        return std::max (1.5 * (1000.0 - std::abs (hz - 100.0)) / 1000.0, 1.0);
    }

    /** The loss FIR's length: 64 taps at 44.1 kHz, scaled with the rate. */
    static int firTaps (double sampleRate) noexcept { return std::max (16, (int) std::lround (64.0 * sampleRate / 44100.0)); }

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

        const double f1 = p.nc * deltaM * mDiff / (p.nc * delta * pinning - coupling * mDiff);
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

    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate;
        period = 1.0 / (factor * sampleRate);
        smoothing = smoothingFor (0.02, sampleRate);
        fadeStep = 1.0 / (0.02 * sampleRate);
        taps = firTaps (sampleRate);

        for (int s = 0; s < 3; ++s)
        {
            const double ips = speedsIps[s];
            fir[(size_t) s] = minimumPhaseFir (taps, sampleRate, [ips] (double hz) { return headLoss (hz, ips); });
        }

        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        for (auto& ch : channels)
        {
            ch.history.assign ((size_t) (2 * taps), 0.0);
            for (int s = 0; s < 3; ++s)
                ch.bump[(size_t) s].setPeak (bumpHz (speedsIps[s]), 2.0, bumpGain (speedsIps[s]), sampleRate);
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
        saturation.snap();
        bias.snap();
        parameters.cook (saturation.current, bias.current);
        activeSpeed = previousSpeed = target.speed;
        fade = 1.0;

        for (auto& ch : channels)
        {
            ch.os.reset();
            ch.hysteresis.reset();
            ch.dc.reset();
            for (auto& b : ch.bump)
                b.reset();
            std::fill (ch.history.begin(), ch.history.end(), 0.0);
            ch.position = 0;
        }
    }

    void setControls (const TapeControls& c) noexcept { target = c; }
    const TapeControls& controls() const noexcept { return target; }

    /** The reference sine's gain through the hysteresis at these controls, after ÷ Drive. */
    double referenceGainFor (const TapeControls& c) const noexcept
    {
        Parameters p;
        p.cook (std::clamp (c.saturation, 0.0, 1.0), std::clamp (c.bias, 0.0, 1.0));
        const double g = gainFor (c.driveDb);
        Hysteresis h;
        return referenceGain (referenceRate, [&] (double x)
        {
            return h.process (std::clamp (g * x, -fieldLimit, fieldLimit), 1.0 / referenceRate, p) / g;
        });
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

        const int count = std::min (numChannels, (int) channels.size());
        for (int n = 0; n < numSamples; ++n)
        {
            drive.step (smoothing);
            if (saturation.moving() || bias.moving())
            {
                saturation.step (smoothing);
                bias.step (smoothing);
                parameters.cook (saturation.current, bias.current);
            }

            const double fading = fade < 1.0 ? fade : 1.0;
            levelMatch.step (smoothing);
            const double compensation = levelMatch.current / drive.current;

            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                // Clipped at the oversampled rate, where it doesn't alias and the half-band's ringing
                // can't take H past the limit. It's far past where the tape saturates.
                double fast[factor];
                ch.os.up (drive.current * finiteOrZero (data[c][n]), fast);
                for (auto& v : fast)
                    v = ch.hysteresis.process (std::clamp (v, -fieldLimit, fieldLimit), period, parameters);
                const double m = ch.dc.process (ch.os.down (fast));

                // Head losses: the history is written twice so that taps read contiguously
                ch.position = (ch.position == 0 ? taps : ch.position) - 1;
                ch.history[(size_t) ch.position] = ch.history[(size_t) (ch.position + taps)] = m;
                const double* x = ch.history.data() + ch.position;

                const double lossed = dot (fir[(size_t) activeSpeed].data(), x);
                double y = ch.bump[(size_t) activeSpeed].process (lossed);
                if (fading < 1.0)
                {
                    const double old = ch.bump[(size_t) previousSpeed].process (dot (fir[(size_t) previousSpeed].data(), x));
                    y = old + fading * (y - old);
                }

                // The idle bumps keep running, so a speed switched to has no stale state. They take
                // the active loss's output: the losses are flat where the bumps are.
                for (int s = 0; s < 3; ++s)
                    if (s != activeSpeed && ! (fading < 1.0 && s == previousSpeed))
                        ch.bump[(size_t) s].process (lossed);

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
        Hysteresis hysteresis;
        Biquad dc;
        std::array<Biquad, 3> bump;
        std::vector<double> history;
        int position = 0;
    };

    double dot (const double* h, const double* x) const noexcept
    {
        double sum = 0.0;
        for (int j = 0; j < taps; ++j)
            sum += h[j] * x[j];
        return sum;
    }

    void applyTargets() noexcept
    {
        drive.target = gainFor (target.driveDb);
        saturation.target = std::clamp (target.saturation, 0.0, 1.0);
        bias.target = std::clamp (target.bias, 0.0, 1.0);
        target.speed = std::clamp (target.speed, 0, 2);
    }

    void updateLevelMatch() noexcept
    {
        if (matchedOnce && ! moved (matched.driveDb, target.driveDb) && ! moved (matched.saturation, target.saturation) && ! moved (matched.bias, target.bias))
            return;
        matched = target;
        matchedOnce = true;
        levelMatch.target = levelMatchFor (referenceGainFor (target));
    }

    TapeControls target, matched;
    bool matchedOnce = false;
    Smoothed drive, saturation, bias, levelMatch;
    Parameters parameters;
    std::array<std::vector<double>, 3> fir;
    std::vector<Channel> channels;
    double sampleRate = 48000.0, period = 1.0 / 96000.0, smoothing = 0.0, fadeStep = 0.0, fade = 1.0;
    int taps = 64, activeSpeed = 1, previousSpeed = 1;
};

using Tape = TapeModel<oversampling>;

//==============================================================================
/**
    Transformer: a saturable magnetizing inductance, driven through the source's resistance. The
    core's flux is the integral of the primary voltage, so the lows saturate first, and more the
    lower they go, with odd harmonics. Normalized, with phi the flux over the core's saturation flux:

        dphi/dt = k x - wc sinh (phi),        y = x - (wc / k) sinh (phi)

    k sets where the core saturates (a full-scale sine starts to at k / 2 pi Hz); wc / k is fixed, so
    a smaller core also has less inductance and a higher low-frequency corner. Trapezoidal rule,
    oversampled, with phi solved by a bracketed Newton iteration (the equation is monotonic, so it
    has one solution).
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
    static constexpr double smallCoreHz = 4000.0;    // where a full-scale sine starts to saturate, Core Size 0%
    static constexpr double defaultCoreHz = 1000.0;  // Core Size 50%
    static constexpr double largeCoreHz = 500.0;     // Core Size 100%
    static constexpr double cornerRatio = 0.01;      // wc / k: the low-frequency corner, as a share of the onset

    /** Where a full-scale sine starts to saturate the core, for a Core Size: a smooth curve (quadratic in
        log frequency) through the three points above. The large end stays close enough to the default
        that full Drive still saturates it clearly. */
    static double onsetHz (double coreSize) noexcept
    {
        const double s = std::clamp (coreSize, 0.0, 1.0);
        const double l0 = std::log (smallCoreHz), l1 = std::log (defaultCoreHz), l2 = std::log (largeCoreHz);
        return std::exp (l0 * 2.0 * (s - 0.5) * (s - 1.0) - l1 * 4.0 * s * (s - 1.0) + l2 * 2.0 * s * (s - 0.5));
    }

    struct Core
    {
        /** The flux is bounded here, so sinh and exp stay finite: sinh (30) is 5e12 times the
            saturation current, which no finite input that the level can reach gets near. */
        static constexpr double phiLimit = 30.0;

        double phi = 0.0, phiDot = 0.0;

        void reset() noexcept { phi = phiDot = 0.0; }

        /** One step of the trapezoidal rule at period t, with k (onset) and wc (corner) in rad/s; returns y. */
        double process (double x, double onset, double corner, double t) noexcept
        {
            // phi = c - a sinh (phi), with c and a from the step
            const double half = 0.5 * t;
            const double c = phi + half * (onset * x + phiDot);
            const double a = half * corner;
            double low = std::clamp (std::min (0.0, c), -phiLimit, 0.0), high = std::clamp (std::max (0.0, c), 0.0, phiLimit);
            double p = std::clamp (phi + t * phiDot, low, high);   // start from Euler's prediction

            for (int i = 0; i < 24; ++i)
            {
                const double e = std::exp (p), inverse = 1.0 / e;
                const double g = p - c + a * 0.5 * (e - inverse);
                const double step = g / (1.0 + a * 0.5 * (e + inverse));
                if (std::abs (step) < 1e-10 * std::max (1.0, std::abs (p)))
                {
                    p -= step;
                    break;
                }

                if (g > 0.0) high = p; else low = p;
                p -= step;
                if (! (p > low && p < high))
                    p = 0.5 * (low + high);   // Newton left the bracket: bisect
            }

            if (! std::isfinite (p))   // NaN in the state: start afresh
            {
                reset();
                return 0.0;
            }

            phi = p;
            phiDot = onset * x - corner * std::sinh (p);
            return phiDot / onset;
        }
    };

    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate;
        period = 1.0 / (factor * sampleRate);
        smoothing = smoothingFor (0.02, sampleRate);
        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        for (auto& ch : channels)
            setDcBlocker (ch.dc, sampleRate);
        reset();
    }

    void reset()
    {
        applyTargets();
        matchedOnce = false;
        updateLevelMatch();
        levelMatch.snap();
        drive.snap();
        coreSize.snap();
        updateCore();
        for (auto& ch : channels)
        {
            ch.os.reset();
            ch.core.reset();
            ch.dc.reset();
        }
    }

    void setControls (const TransformerControls& c) noexcept { target = c; }
    const TransformerControls& controls() const noexcept { return target; }

    /** The reference sine's gain through the core at these controls. */
    double referenceGainFor (const TransformerControls& c) const noexcept
    {
        const double g = gainFor (c.driveDb), kk = 2.0 * pi * onsetHz (c.coreSize);
        Core core;
        return referenceGain (referenceRate, [&] (double x) { return core.process (g * x, kk, cornerRatio * kk, 1.0 / referenceRate) / g; });
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        applyTargets();
        updateLevelMatch();
        const int count = std::min (numChannels, (int) channels.size());

        for (int n = 0; n < numSamples; ++n)
        {
            drive.step (smoothing);
            levelMatch.step (smoothing);
            if (coreSize.moving())
            {
                coreSize.step (smoothing);
                updateCore();
            }
            const double compensation = levelMatch.current / drive.current;

            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                double fast[factor];
                ch.os.up (drive.current * finiteOrZero (data[c][n]), fast);
                for (auto& v : fast)
                    v = ch.core.process (v, k, wc, period);
                data[c][n] = (float) (ch.dc.process (ch.os.down (fast)) * compensation);
            }
        }
    }

private:
    struct Channel
    {
        Oversampler<factor> os;
        Core core;
        Biquad dc;
    };

    void applyTargets() noexcept
    {
        drive.target = gainFor (target.driveDb);
        coreSize.target = std::clamp (target.coreSize, 0.0, 1.0);
    }

    void updateCore() noexcept
    {
        k = 2.0 * pi * onsetHz (coreSize.current);
        wc = cornerRatio * k;
    }

    void updateLevelMatch() noexcept
    {
        if (matchedOnce && ! moved (matched.driveDb, target.driveDb) && ! moved (matched.coreSize, target.coreSize))
            return;
        matched = target;
        matchedOnce = true;
        levelMatch.target = levelMatchFor (referenceGainFor (target));
    }

    TransformerControls target, matched;
    bool matchedOnce = false;
    Smoothed drive, coreSize, levelMatch;
    std::vector<Channel> channels;
    double sampleRate = 48000.0, period = 1.0 / (factor * 48000.0), smoothing = 0.0, k = 1.0, wc = 0.1;
};

using Transformer = TransformerModel<oversampling>;

//==============================================================================
/**
    Tube: Tube2's waveshapers, oversampled: an asymmetric stage, a power series whose
    order (1 to 10, continuous here) sets the character, and a slew-dependent stage. Normalized to
    unity gain at low levels.
*/
struct TubeControls
{
    double character = 0.5;   // 0-1: Tube2's Tube knob
    double driveDb = 0.0;
};

template <int factor>
class TubeModel
{
public:
    /** Drive 0 dB is Tube2's default Input Pad. */
    static constexpr double padAtZeroDb = 0.5;

    static double powerFor (double character) noexcept { return 1.0 + 9.0 * (1.0 - std::clamp (character, 0.0, 1.0)); }

    /** Tube2's chain for one sample, normalized to unity small-signal gain. xPrev is the slew
        stage's memory; slewScale scales the slew per sample to 44.1 kHz. */
    static double shape (double x, double p, double slewScale, double& xPrev) noexcept
    {
        // Tube2 clamps hard at +-1 here; Curve's Drive goes 18 dB past where Tube2's does, so a soft knee
        x = softLimit (x, 1.0, 0.7);

        // Asymmetric: flatter below, pointier above
        x /= p;
        const double sharpen = x < 0.0 ? 1.0 + std::sqrt (-x) : 1.0 - std::sqrt (x);
        x -= x * std::abs (x) * sharpen * 0.25;
        x *= p;

        // The power series: p widens the linear region
        const double gainScaling = 1.0 / (p + 1.0);
        const double outputScaling = 1.0 + 1.0 / p;
        x -= std::copysign (std::pow (std::abs (x), p + 1.0), x) * gainScaling;
        x *= outputScaling;

        // Slew-dependent: "hysteresis and spiky fuzz"
        const double slew = (xPrev - x) * slewScale;
        xPrev = x;
        const double t = slew > 0.0 ? 1.0 + 0.5 * std::sqrt (slew) : 1.0 - 0.5 * std::sqrt (-slew);
        x -= x * std::abs (x) * t * gainScaling;

        // Tube2's output clamp, as a soft knee (it was a hard clipper once driven)
        return softLimit (x, 0.52, 0.5) / outputScaling;
    }

    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate;
        smoothing = smoothingFor (0.02, sampleRate);
        slewScale = factor * sampleRate / 44100.0;
        channels.assign ((size_t) std::max (1, numChannels), Channel {});
        for (auto& ch : channels)
            setDcBlocker (ch.dc, sampleRate);
        reset();
    }

    void reset()
    {
        applyTargets();
        matchedOnce = false;
        updateLevelMatch();
        levelMatch.snap();
        pad.snap();
        power.snap();
        for (auto& ch : channels)
        {
            ch.os.reset();
            ch.dc.reset();
            ch.xPrev = 0.0;
        }
    }

    void setControls (const TubeControls& c) noexcept { target = c; }
    const TubeControls& controls() const noexcept { return target; }

    /** The reference sine's gain through the shapers at these controls, after ÷ the pad. */
    double referenceGainFor (const TubeControls& c) const noexcept
    {
        const double pd = padAtZeroDb * gainFor (c.driveDb), pw = powerFor (c.character);
        double xPrev = 0.0;
        return referenceGain (referenceRate, [&] (double x) { return shape (pd * x, pw, referenceRate / 44100.0, xPrev) / pd; });
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        applyTargets();
        updateLevelMatch();
        const int count = std::min (numChannels, (int) channels.size());

        for (int n = 0; n < numSamples; ++n)
        {
            pad.step (smoothing);
            power.step (smoothing);
            levelMatch.step (smoothing);
            const double p = power.current;
            const double compensation = levelMatch.current / pad.current;

            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];
                double fast[factor];
                ch.os.up (pad.current * finiteOrZero (data[c][n]), fast);
                for (auto& v : fast)
                    v = shape (v, p, slewScale, ch.xPrev);
                data[c][n] = (float) (ch.dc.process (ch.os.down (fast)) * compensation);
            }
        }
    }

private:
    struct Channel
    {
        Oversampler<factor> os;
        Biquad dc;
        double xPrev = 0.0;
    };

    void applyTargets() noexcept
    {
        pad.target = padAtZeroDb * gainFor (target.driveDb);
        power.target = powerFor (target.character);
    }

    void updateLevelMatch() noexcept
    {
        if (matchedOnce && ! moved (matched.driveDb, target.driveDb) && ! moved (matched.character, target.character))
            return;
        matched = target;
        matchedOnce = true;
        levelMatch.target = levelMatchFor (referenceGainFor (target));
    }

    TubeControls target, matched;
    bool matchedOnce = false;
    Smoothed pad, power, levelMatch;
    std::vector<Channel> channels;
    double sampleRate = 48000.0, smoothing = 0.0, slewScale = 2.0;
};
using Tube = TubeModel<oversampling>;
}
