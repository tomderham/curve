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
#include <vector>

//==============================================================================
/**
    The Graphic EQ node's processing: the circuit of a classic seven-band graphic EQ pedal, solved
    as it is, so the bands interact and narrow as they go up, as on the pedal.

    The circuit is the usual one-op-amp graphic EQ. The input reaches the op-amp's + input through
    Rin, and the output comes back to its - input through Rf, the same value, so with every slider
    centered the gain is exactly 1. Each slider is a 10k pot from the + input to the - input, and
    its wiper goes to ground through a series resonant circuit: a capacitor, then a gyrator (an
    op-amp made to act as an inductor, L = R1 R2 C2, with R2 in series and R1 across it). At the
    band's frequency the circuit's impedance falls to about R2: with the wiper at the + end it
    shunts the input there, a cut; at the - end it shunts the feedback, a boost. In between, the
    pot's two halves set how much of each, so the further a slider goes, the narrower its band, and
    neighboring bands add up as the circuit adds them, not as separate filters would. The top band
    is a capacitor and a resistor instead of a gyrator: a shelf above its corner. The sliders'
    marks are each band's own boost or cut at its center (SliderLaw), not the pots' travel.

    Both voicings' parts are from the pedals' documentation: the guitar pedal, 100 Hz to 6.4 kHz,
    and its bass version, 62 Hz to 4 kHz. The bands peak within 10% of the panel's frequencies
    (the bass's 125 Hz at 115 Hz). Rin and Rf are 3.3k in both.

    Around the circuit, the pedals boost the treble going in (up to 21 dB, from 2 kHz) and cut it
    by exactly as much coming out, to lower the hiss: with everything between them linear, the
    two cancel, so neither is modeled.

    The circuit is solved by modified nodal analysis, with the capacitors' voltages and the
    inductors' currents as its states, then discretized by the trapezoidal rule (the bilinear
    transform). Each band's parts are scaled first so that its center lands exactly where the
    analog circuit has it, at any sample rate (prewarping, per band). The states are the parts'
    own voltages and currents, so a slider can move while sound plays without a click: the
    matrices are rebuilt every 32 samples while any slider glides, and the circuit carries on.

    The level control is the same kind of circuit, flat: a 10k pot between an op-amp's inputs, fed
    through 10k and with 10k feedback, its wiper to ground through 2.2k, so +-14.9 dB at the ends
    (1 + 10k / 2.2k). Its marks are its gain, scaled to that, as the bands' are (its 10 uF
    capacitor's 7 Hz corner isn't modeled). The pedal's noise and clipping aren't modeled: it's
    clean at any level.

    Plain C++17, no JUCE: tested on its own (tests/graphic-eq-dsp).
*/
namespace GraphicEqDsp
{
constexpr int numBands = 7;
constexpr double sliderRangeDb = 15.0;    // the panel's marks at the ends of each slider
constexpr double levelRangeDb = 15.0;     // the Level control's panel marks

enum class Voicing { guitar = 0, bass = 1 };

/** The Level control's gain at its ends: 1 + 10k / 2.2k, 14.9 dB. */
inline double levelFullDb() noexcept { return 20.0 * std::log10 (1.0 + 10e3 / 2.2e3); }

/** The Level control's gain for its mark, in dB. */
inline double levelGainDb (double markDb) noexcept
{
    return std::clamp (markDb, -levelRangeDb, levelRangeDb) / levelRangeDb * levelFullDb();
}

/** A band's panel frequency and label. */
struct BandName
{
    double hz;
    const char* label;
};

inline const std::array<BandName, numBands>& bandNames (Voicing voicing)
{
    static const std::array<BandName, numBands> guitar { { { 100.0, "100" }, { 200.0, "200" }, { 400.0, "400" }, { 800.0, "800" },
                                                           { 1600.0, "1.6k" }, { 3200.0, "3.2k" }, { 6400.0, "6.4k" } } };
    static const std::array<BandName, numBands> bass { { { 62.0, "62" }, { 125.0, "125" }, { 250.0, "250" }, { 500.0, "500" },
                                                         { 1000.0, "1k" }, { 2000.0, "2k" }, { 4000.0, "4k" } } };
    return voicing == Voicing::bass ? bass : guitar;
}

/** A band's parts: a gyrator band (seriesC, then R1, R2 and C2 for the gyrator), or, with R1 = 0,
    the top band's capacitor and resistor (seriesC and R2). */
struct BandParts
{
    double seriesC, r1, r2, c2;
};

inline const std::array<BandParts, numBands>& bandParts (Voicing voicing)
{
    static const std::array<BandParts, numBands> guitar { {
        { 1.5e-6,  100e3, 330.0, 56e-9 },     // 100 Hz (95 Hz)
        { 680e-9,  82e3,  330.0, 33e-9 },     // 200 Hz (204 Hz)
        { 330e-9,  100e3, 330.0, 15e-9 },     // 400 Hz (394 Hz)
        { 150e-9,  100e3, 330.0, 8.2e-9 },    // 800 Hz (790 Hz)
        { 100e-9,  82e3,  330.0, 3.9e-9 },    // 1.6 kHz (1.55 kHz)
        { 39e-9,   82e3,  330.0, 2.2e-9 },    // 3.2 kHz (3.30 kHz)
        { 47e-9,   0.0,   820.0, 0.0 },       // 6.4 kHz: a shelf from 4.1 kHz
    } };
    static const std::array<BandParts, numBands> bass { {
        { 2.2e-6,  100e3, 330.0, 82e-9 },     // 62 Hz (65 Hz)
        { 1.5e-6,  82e3,  330.0, 47e-9 },     // 125 Hz (115 Hz)
        { 470e-9,  100e3, 330.0, 22e-9 },     // 250 Hz (272 Hz)
        { 220e-9,  100e3, 330.0, 12e-9 },     // 500 Hz (539 Hz)
        { 150e-9,  82e3,  330.0, 5.6e-9 },    // 1 kHz (1.06 kHz)
        { 68e-9,   82e3,  330.0, 3.3e-9 },    // 2 kHz (2.04 kHz)
        { 68e-9,   0.0,   560.0, 0.0 },       // 4 kHz: a shelf from 4.2 kHz
    } };
    return voicing == Voicing::bass ? bass : guitar;
}

constexpr double potOhms = 10e3;
constexpr double inputOhms = 3.3e3;       // Rin, and Rf the same
constexpr double potEndOhms = 1.0;        // what's left of a pot's track with its wiper at the end

//==============================================================================
namespace detail
{
    /** Solves a x = b in place by Gaussian elimination with partial pivoting: a is n x n,
        row-major, b is n x m. a is destroyed; b becomes x. */
    template <typename T>
    void solve (T* a, T* b, int n, int m) noexcept
    {
        for (int col = 0; col < n; ++col)
        {
            int pivot = col;
            for (int r = col + 1; r < n; ++r)
                if (std::abs (a[r * n + col]) > std::abs (a[pivot * n + col]))
                    pivot = r;
            if (pivot != col)
            {
                for (int c = 0; c < n; ++c) std::swap (a[col * n + c], a[pivot * n + c]);
                for (int c = 0; c < m; ++c) std::swap (b[col * m + c], b[pivot * m + c]);
            }
            const T diag = a[col * n + col];
            if (std::abs (diag) <= 0.0)     // singular: can't happen with every part in place
                continue;
            for (int r = col + 1; r < n; ++r)
            {
                const T f = a[r * n + col] / diag;
                if (std::abs (f) <= 0.0)        // the network is sparse: most rows have nothing to clear
                    continue;
                for (int c = col; c < n; ++c) a[r * n + c] -= f * a[col * n + c];
                for (int c = 0; c < m; ++c)   b[r * m + c] -= f * b[col * m + c];
            }
        }
        for (int r = n - 1; r >= 0; --r)
        {
            const T diag = a[r * n + r];
            for (int c = 0; c < m; ++c)
            {
                T sum = b[r * m + c];
                for (int k = r + 1; k < n; ++k)
                    sum -= a[r * n + k] * b[k * m + c];
                b[r * m + c] = std::abs (diag) > 0.0 ? sum / diag : T (0);
            }
        }
    }
}

//==============================================================================
/** The analog circuit's response at a frequency, solved directly: the nodes' admittances, the
    op-amp ideal. wipers: each slider's wiper, 0 at the + input's end (cut) to 1 at the - input's
    (boost). */
inline std::complex<double> analogResponse (Voicing voicing, const std::array<double, numBands>& wipers, double hz) noexcept
{
    using C = std::complex<double>;
    const C s (0.0, 2.0 * 3.14159265358979323846 * hz);
    const auto& parts = bandParts (voicing);

    // Unknowns: P, N, O and each band's wiper, with 1 V in
    constexpr int n = 3 + numBands, p = 0, nIn = 1, o = 2;
    std::array<C, n * n> y {};
    std::array<C, n> i {};
    const auto add = [&] (int from, int to, C g)
    {
        y[(size_t) (from * n + from)] += g;
        if (to >= 0)
        {
            y[(size_t) (to * n + to)] += g;
            y[(size_t) (from * n + to)] -= g;
            y[(size_t) (to * n + from)] -= g;
        }
    };
    add (p, -1, 1.0 / inputOhms);
    i[p] = 1.0 / inputOhms;
    y[(size_t) (nIn * n + nIn)] += 1.0 / inputOhms;    // Rf, from N's side (O's row is the op-amp's)
    y[(size_t) (nIn * n + o)] -= 1.0 / inputOhms;
    for (int k = 0; k < numBands; ++k)
    {
        const auto& part = parts[(size_t) k];
        const double x = std::clamp (wipers[(size_t) k], 0.0, 1.0);
        const int w = 3 + k;
        add (p, w, 1.0 / std::max (potEndOhms, x * potOhms));
        add (w, nIn, 1.0 / std::max (potEndOhms, (1.0 - x) * potOhms));
        const C z = part.r1 > 0.0 ? 1.0 / (s * part.seriesC) + 1.0 / (1.0 / part.r1 + 1.0 / (part.r2 + s * part.r1 * part.r2 * part.c2))
                                  : part.r2 + 1.0 / (s * part.seriesC);
        add (w, -1, 1.0 / z);
    }
    for (int col = 0; col < n; ++col)
        y[(size_t) (o * n + col)] = 0.0;
    y[(size_t) (o * n + p)] = 1.0;
    y[(size_t) (o * n + nIn)] = -1.0;
    detail::solve (y.data(), i.data(), n, 1);
    return i[(size_t) o];
}

/** Where a band's gain is read for its slider's law: a gyrator band's resonance, where its peak
    is; the top band's shelf, an octave above its panel frequency. */
inline double lawHz (Voicing voicing, int band) noexcept
{
    const auto& part = bandParts (voicing)[(size_t) band];
    if (part.r1 > 0.0)
        return 1.0 / (2.0 * 3.14159265358979323846 * std::sqrt (part.r1 * part.r2 * part.c2 * part.seriesC));
    return 2.0 * bandNames (voicing)[(size_t) band].hz;
}

/**
    The sliders' law: where a panel mark puts a pot's wiper. With linear pots in this circuit,
    nearly all the boost comes in the last fifth of the travel (+12 on the panel would be about
    +5 dB), which isn't how the pedal feels to play; so the law is set by the circuit instead: a
    mark is the band's own boost or cut at its center, in dB, scaled to what the band reaches at
    the end of its travel (from about 11 dB for the guitar's top shelf to 17 dB for its 100 Hz).
    Built once, from the analog circuit (about 15,000 solves, a few milliseconds), the first time
    it's used.
*/
class SliderLaw
{
public:
    static const SliderLaw& get()
    {
        static const SliderLaw law;
        return law;
    }

    /** The wiper for a mark, -15 to +15 dB: 0 at the cut end, 0.5 at the center, 1 at the boost end. */
    double wiper (Voicing voicing, int band, double markDb) const noexcept
    {
        const auto& gains = gainDb[voicing == Voicing::bass ? 1 : 0][(size_t) std::clamp (band, 0, numBands - 1)];
        const double fraction = std::clamp (std::abs (markDb) / sliderRangeDb, 0.0, 1.0);
        const double wanted = fraction * gains.back();
        const auto above = std::lower_bound (gains.begin(), gains.end(), wanted);
        double travel = 1.0;    // from the center to the end, 0 to 1
        if (above == gains.begin())
            travel = 0.0;
        else if (above != gains.end())
        {
            const auto index = (size_t) (above - gains.begin());
            const double low = gains[index - 1], high = gains[index];
            const double between = high > low ? (wanted - low) / (high - low) : 0.0;
            travel = ((double) (index - 1) + between) / (double) (points - 1);
        }
        return 0.5 + (markDb < 0.0 ? -0.5 : 0.5) * travel;
    }

    /** What a band reaches at the end of its travel, alone, at its center (dB). */
    double fullBoostDb (Voicing voicing, int band) const noexcept
    {
        return gainDb[voicing == Voicing::bass ? 1 : 0][(size_t) std::clamp (band, 0, numBands - 1)].back();
    }

private:
    static constexpr int points = 1025;

    SliderLaw()
    {
        for (int v = 0; v < 2; ++v)
            for (int k = 0; k < numBands; ++k)
            {
                const auto voicing = (Voicing) v;
                const double hz = lawHz (voicing, k);
                std::array<double, numBands> wipers;
                wipers.fill (0.5);
                auto& gains = gainDb[(size_t) v][(size_t) k];
                for (int i = 0; i < points; ++i)
                {
                    wipers[(size_t) k] = 0.5 + 0.5 * (double) i / (double) (points - 1);
                    gains[(size_t) i] = 20.0 * std::log10 (std::abs (analogResponse (voicing, wipers, hz)));
                    if (i > 0)    // rising, for the search (it does: this only guards rounding)
                        gains[(size_t) i] = std::max (gains[(size_t) i], gains[(size_t) i - 1]);
                }
            }
    }

    std::array<std::array<std::array<double, points>, numBands>, 2> gainDb {};
};

/** The wipers for a voicing's marks. */
inline std::array<double, numBands> wipersFor (Voicing voicing, const std::array<double, numBands>& marksDb) noexcept
{
    const auto& law = SliderLaw::get();
    std::array<double, numBands> wipers {};
    for (int k = 0; k < numBands; ++k)
        wipers[(size_t) k] = law.wiper (voicing, k, marksDb[(size_t) k]);
    return wipers;
}

//==============================================================================
/**
    The circuit at one setting of the sliders, discretized at a sample rate:
        s[n+1] = A s[n] + B u[n],   y[n] = C s[n] + D u[n]
    with s the parts' states less the input's share (x = s + Bx u, the trapezoidal rule's form
    without a sample of lookahead). Building one solves the circuit (about 50,000 operations),
    with no allocation: the audio thread rebuilds it while a slider glides.
*/
class Circuit
{
public:
    // Six gyrator bands (a series capacitor and an inductor each) and the top band's capacitor
    static constexpr int numStates = 13;

    /** wipers: each slider's wiper, 0 to 1 (wipersFor()). */
    void design (Voicing voicing, const std::array<double, numBands>& wipers, double sampleRate) noexcept
    {
        const auto& parts = bandParts (voicing);
        const double h = 0.5 / sampleRate;

        // Nodes: 0 in, 1 P (+ input), 2 N (- input), 3 O (output), then per band its wiper W, and
        // for a gyrator band X (between the series capacitor and the gyrator) and Y (between R2 and
        // the inductor), or for the top band Z (between the resistor and the capacitor).
        // Then the unknown currents: the input source, each capacitor, the op-amp's output.
        constexpr int in = 0, p = 1, nIn = 2, out = 3;
        int nodes = 4;
        struct Reactive { int a, b; double value; bool inductor; };
        std::array<Reactive, numStates> reactives {};
        struct Resistor { int a, b; double ohms; };
        std::array<Resistor, 4 + 5 * numBands> resistors {};
        int numResistors = 0, numReactives = 0;

        resistors[(size_t) numResistors++] = { in, p, inputOhms };
        resistors[(size_t) numResistors++] = { out, nIn, inputOhms };

        for (int k = 0; k < numBands; ++k)
        {
            const auto& part = parts[(size_t) k];
            const double wiper = std::clamp (wipers[(size_t) k], 0.0, 1.0);
            const int w = nodes++;
            resistors[(size_t) numResistors++] = { p, w, std::max (potEndOhms, wiper * potOhms) };
            resistors[(size_t) numResistors++] = { w, nIn, std::max (potEndOhms, (1.0 - wiper) * potOhms) };

            // Each band's parts scaled together so that its digital center is its analog one
            const bool gyrator = part.r1 > 0.0;
            const double l = gyrator ? part.r1 * part.r2 * part.c2 : 0.0;
            const double centerHz = gyrator ? 1.0 / (2.0 * pi * std::sqrt (l * part.seriesC)) : bandNames (voicing)[(size_t) k].hz;
            const double scale = warpScale (centerHz, sampleRate);

            if (gyrator)
            {
                const int x = nodes++, y = nodes++;
                reactives[(size_t) numReactives++] = { w, x, part.seriesC * scale, false };
                resistors[(size_t) numResistors++] = { x, -1, part.r1 };
                resistors[(size_t) numResistors++] = { x, y, part.r2 };
                reactives[(size_t) numReactives++] = { y, -1, l * scale, true };
            }
            else
            {
                const int z = nodes++;
                resistors[(size_t) numResistors++] = { w, z, part.r2 };
                reactives[(size_t) numReactives++] = { z, -1, part.seriesC * scale, false };
            }
        }

        // The capacitors' current unknowns follow the nodes, then the source's and the op-amp's
        int numCaps = 0;
        std::array<int, numStates> capRow {};
        for (int i = 0; i < numReactives; ++i)
            if (! reactives[(size_t) i].inductor)
                capRow[(size_t) i] = nodes + numCaps++;
        const int sourceRow = nodes + numCaps;
        const int opAmpRow = sourceRow + 1;
        const int size = opAmpRow + 1;

        // m: the network, with the capacitors as voltage sources and the inductors as current
        // sources; rhs: how the states (columns 0..12) and the input (column 13) drive it
        constexpr int cols = numStates + 1;
        std::fill (m.begin(), m.end(), 0.0);
        std::fill (rhs.begin(), rhs.end(), 0.0);
        const auto at = [&] (int row, int col) -> double& { return m[(size_t) (row * size + col)]; };
        const auto rhsAt = [&] (int row, int col) -> double& { return rhs[(size_t) (row * cols + col)]; };

        for (int i = 0; i < numResistors; ++i)
        {
            const auto& r = resistors[(size_t) i];
            const double g = 1.0 / r.ohms;
            at (r.a, r.a) += g;
            if (r.b >= 0)
            {
                at (r.b, r.b) += g;
                at (r.a, r.b) -= g;
                at (r.b, r.a) -= g;
            }
        }

        const auto voltageSource = [&] (int row, int from, int to)
        {
            at (from, row) += 1.0;
            at (row, from) += 1.0;
            if (to >= 0)
            {
                at (to, row) -= 1.0;
                at (row, to) -= 1.0;
            }
        };

        for (int i = 0; i < numReactives; ++i)
        {
            const auto& r = reactives[(size_t) i];
            if (r.inductor)
            {
                // Its current flows from a to b: out of a, into b
                rhsAt (r.a, i) -= 1.0;
                if (r.b >= 0)
                    rhsAt (r.b, i) += 1.0;
            }
            else
            {
                voltageSource (capRow[(size_t) i], r.a, r.b);
                rhsAt (capRow[(size_t) i], i) = 1.0;
            }
        }

        voltageSource (sourceRow, in, -1);
        rhsAt (sourceRow, numStates) = 1.0;

        // The ideal op-amp: its output supplies whatever current holds its inputs equal
        at (out, opAmpRow) += 1.0;
        at (opAmpRow, p) = 1.0;
        at (opAmpRow, nIn) = -1.0;

        detail::solve (m.data(), rhs.data(), size, cols);

        // The continuous state equations: C dv/dt = i, L di/dt = v
        std::array<double, numStates * cols> ac {};    // [Ac | Bc]
        for (int i = 0; i < numReactives; ++i)
        {
            const auto& r = reactives[(size_t) i];
            for (int col = 0; col < cols; ++col)
            {
                const double v = r.inductor ? rhsAt (r.a, col) - (r.b >= 0 ? rhsAt (r.b, col) : 0.0)
                                            : rhsAt (capRow[(size_t) i], col);
                ac[(size_t) (i * cols + col)] = v / r.value;
            }
        }

        // The trapezoidal rule: (I - h Ac) x[n+1] = (I + h Ac) x[n] + h Bc (u[n] + u[n+1])
        std::array<double, numStates * numStates> left {};
        std::array<double, numStates * cols> right {};
        for (int r = 0; r < numStates; ++r)
            for (int col = 0; col < numStates; ++col)
            {
                const double v = h * ac[(size_t) (r * cols + col)];
                left[(size_t) (r * numStates + col)] = (r == col ? 1.0 : 0.0) - v;
                right[(size_t) (r * cols + col)] = (r == col ? 1.0 : 0.0) + v;
            }
        for (int r = 0; r < numStates; ++r)
            right[(size_t) (r * cols + numStates)] = h * ac[(size_t) (r * cols + numStates)];
        detail::solve (left.data(), right.data(), numStates, cols);

        // x[n+1] = Ad x[n] + Bx (u[n] + u[n+1]); with s = x - Bx u:
        // s[n+1] = Ad s[n] + (Ad + I) Bx u[n], y = Cx s + (Cx Bx + Dx) u
        for (int r = 0; r < numStates; ++r)
        {
            for (int col = 0; col < numStates; ++col)
                transition[(size_t) (r * numStates + col)] = right[(size_t) (r * cols + col)];
            inputShare[(size_t) r] = right[(size_t) (r * cols + numStates)];
        }
        for (int r = 0; r < numStates; ++r)
        {
            double sum = inputShare[(size_t) r];
            for (int col = 0; col < numStates; ++col)
                sum += transition[(size_t) (r * numStates + col)] * inputShare[(size_t) col];
            input[(size_t) r] = sum;
        }
        double shared = 0.0;
        for (int col = 0; col < numStates; ++col)
        {
            output[(size_t) col] = rhsAt (out, col);
            shared += output[(size_t) col] * inputShare[(size_t) col];
        }
        direct = shared + rhsAt (out, numStates);
    }

    /** The response at a frequency, as the digital circuit has it (what's heard, not the analog
        ideal): for drawing, off the audio thread. */
    std::complex<double> response (double hz, double sampleRate) const noexcept
    {
        using C = std::complex<double>;
        const C z = std::polar (1.0, 2.0 * pi * hz / sampleRate);
        std::array<C, numStates * numStates> zia {};
        std::array<C, numStates> rb {};
        for (int r = 0; r < numStates; ++r)
        {
            for (int col = 0; col < numStates; ++col)
                zia[(size_t) (r * numStates + col)] = (r == col ? z : C (0.0)) - transition[(size_t) (r * numStates + col)];
            rb[(size_t) r] = input[(size_t) r];
        }
        detail::solve (zia.data(), rb.data(), numStates, 1);
        C y = direct;
        for (int col = 0; col < numStates; ++col)
            y += output[(size_t) col] * rb[(size_t) col];
        return y;
    }

    static constexpr double pi = 3.14159265358979323846;

    // The matrices, public for the processor's inner loop: s[n+1] = transition s[n] + input u[n],
    // y[n] = output . s[n] + direct u[n], and the input's share of the states, x = s + inputShare u
    std::array<double, numStates * numStates> transition {};
    std::array<double, numStates> input {}, output {}, inputShare {};
    double direct = 1.0;

private:
    /** How much to scale a band's reactive parts so that the bilinear transform puts its center
        where the analog circuit has it. */
    static double warpScale (double hz, double sampleRate) noexcept
    {
        const double w = pi * std::min (hz, 0.45 * sampleRate) / sampleRate;
        return w / std::tan (w);
    }

    // Working space, so that designing allocates nothing: 4 + 3 x 6 + 2 nodes, 7 capacitors, the
    // source and the op-amp
    static constexpr int maxSize = 4 + 3 * (numBands - 1) + 2 + numBands + 2;
    std::array<double, maxSize * maxSize> m {};
    std::array<double, maxSize * (numStates + 1)> rhs {};
};

//==============================================================================
/** What the processor is told: the voicing, each slider's panel mark and the level, in dB. */
struct Controls
{
    Voicing voicing = Voicing::guitar;
    std::array<double, numBands> sliderDb {};
    double levelDb = 0.0;
};

/**
    The pedal: the circuit for any number of channels, each with its own states, with the sliders
    and the level gliding to where they're set (about 20 ms), and a switch of voicing crossfaded
    over 20 ms from the old circuit to the new.
*/
class Equalizer
{
public:
    void prepare (double newSampleRate, int maxChannels)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        channels = std::max (1, maxChannels);
        SliderLaw::get();    // built here, off the audio thread, the first time
        for (auto& side : sides)
        {
            side.states.assign ((size_t) (channels * Circuit::numStates), 0.0);
            side.lastInput.assign ((size_t) channels, 0.0);
        }
        glide = 1.0 - std::exp (-1.0 / (0.02 * sampleRate / blockSize));
        fadeStep = 1.0 / (0.02 * sampleRate);
        snapToControls();
    }

    void setControls (const Controls& c) noexcept { target = c; }

    /** Silences the circuit and jumps to the controls set, without gliding. */
    void reset() noexcept
    {
        snapToControls();
        for (auto& side : sides)
        {
            std::fill (side.states.begin(), side.states.end(), 0.0);
            std::fill (side.lastInput.begin(), side.lastInput.end(), 0.0);
        }
    }

    /** In place, on up to the channels prepared (any more pass through). The controls are
        followed every 32 samples, counted across calls, so how the host splits its blocks doesn't
        change the result. */
    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        numChannels = std::min (numChannels, channels);

        // A NaN or infinity let in would stay in the filters for good: silence instead
        for (int c = 0; c < numChannels; ++c)
            for (int n = 0; n < numSamples; ++n)
                if (! std::isfinite (data[c][n]))
                    data[c][n] = 0.0f;
        for (int start = 0; start < numSamples;)
        {
            if (untilUpdate <= 0)
            {
                update();
                untilUpdate = blockSize;
            }
            const int length = std::min (untilUpdate, numSamples - start);

            if (fade >= 1.0)
            {
                auto& side = sides[(size_t) current];
                for (int ch = 0; ch < numChannels; ++ch)
                    runCircuit (side, ch, data[ch] + start, length, levelGain, levelStep);
            }
            else
            {
                // Crossfading from the old voicing to the new: the old circuit runs on a copy
                auto& newSide = sides[(size_t) current];
                auto& oldSide = sides[(size_t) (1 - current)];
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    std::array<float, blockSize> old {};
                    std::copy (data[ch] + start, data[ch] + start + length, old.begin());
                    runCircuit (oldSide, ch, old.data(), length, levelGain, levelStep);
                    runCircuit (newSide, ch, data[ch] + start, length, levelGain, levelStep);
                    double f = fade;
                    for (int n = 0; n < length; ++n)
                    {
                        f = std::min (1.0, f + fadeStep);
                        data[ch][start + n] = (float) (old[(size_t) n] + f * (data[ch][start + n] - old[(size_t) n]));
                    }
                }
                fade = std::min (1.0, fade + fadeStep * length);
            }
            levelGain += levelStep * length;
            untilUpdate -= length;
            start += length;
        }
    }

    double getSampleRate() const noexcept { return sampleRate; }

private:
    std::array<double, numBands> clampedMarks() const noexcept
    {
        std::array<double, numBands> m {};
        for (int k = 0; k < numBands; ++k)
            m[(size_t) k] = std::clamp (target.sliderDb[(size_t) k], -sliderRangeDb, sliderRangeDb);
        return m;
    }

    static constexpr int blockSize = 32;

    struct Side
    {
        Circuit circuit;
        Voicing voicing = Voicing::guitar;
        std::array<double, numBands> designedMarks {};
        std::vector<double> states, lastInput;
    };

    void snapToControls() noexcept
    {
        current = 0;
        fade = 1.0;
        untilUpdate = 0;
        auto& side = sides[0];
        side.voicing = target.voicing;
        marks = clampedMarks();
        side.designedMarks = marks;
        side.circuit.design (side.voicing, wipersFor (side.voicing, marks), sampleRate);
        level = std::clamp (target.levelDb, -levelRangeDb, levelRangeDb);
        levelGain = std::pow (10.0, levelGainDb (level) / 20.0);
        levelStep = 0.0;
    }

    /** Once a block: glides the sliders (in dB, as marked) and the level, and rebuilds the circuit
        if a slider moved. */
    void update() noexcept
    {
        if (target.voicing != sides[(size_t) current].voicing)
        {
            // The new voicing starts from silence, at its sliders as set, and fades in
            current = 1 - current;
            auto& side = sides[(size_t) current];
            side.voicing = target.voicing;
            marks = clampedMarks();
            side.designedMarks = marks;
            side.circuit.design (side.voicing, wipersFor (side.voicing, marks), sampleRate);
            std::fill (side.states.begin(), side.states.end(), 0.0);
            std::fill (side.lastInput.begin(), side.lastInput.end(), 0.0);
            fade = 0.0;
        }

        auto& side = sides[(size_t) current];
        bool moved = false;
        const auto to = clampedMarks();
        for (int k = 0; k < numBands; ++k)
        {
            auto& m = marks[(size_t) k];
            m += glide * (to[(size_t) k] - m);
            if (std::abs (to[(size_t) k] - m) < 1e-3)
                m = to[(size_t) k];
            if (std::abs (m - side.designedMarks[(size_t) k]) > 1e-4)
                moved = true;
        }
        if (moved)
            redesign (side);

        const double toLevel = std::clamp (target.levelDb, -levelRangeDb, levelRangeDb);
        level += glide * (toLevel - level);
        if (std::abs (toLevel - level) < 1e-4)
            level = toLevel;
        levelStep = (std::pow (10.0, levelGainDb (level) / 20.0) - levelGain) / blockSize;
    }

    /** A new circuit for the wipers, carrying on from the parts' voltages and currents. */
    void redesign (Side& side) noexcept
    {
        constexpr int ns = Circuit::numStates;
        const auto oldShare = side.circuit.inputShare;
        side.circuit.design (side.voicing, wipersFor (side.voicing, marks), sampleRate);
        side.designedMarks = marks;
        for (int ch = 0; ch < channels; ++ch)
        {
            double* s = side.states.data() + ch * ns;
            const double u = side.lastInput[(size_t) ch];
            for (int i = 0; i < ns; ++i)
                s[i] += (oldShare[(size_t) i] - side.circuit.inputShare[(size_t) i]) * u;
        }
    }

    static void runCircuit (Side& side, int ch, float* io, int length, double gain, double gainStep) noexcept
    {
        constexpr int ns = Circuit::numStates;
        const auto& cc = side.circuit;
        double* s = side.states.data() + ch * ns;
        std::array<double, ns> next {};
        double u = side.lastInput[(size_t) ch];
        for (int n = 0; n < length; ++n)
        {
            u = (double) io[n];
            double y = cc.direct * u;
            for (int i = 0; i < ns; ++i)
                y += cc.output[(size_t) i] * s[i];
            for (int r = 0; r < ns; ++r)
            {
                const double* row = cc.transition.data() + r * ns;
                double sum = cc.input[(size_t) r] * u;
                for (int i = 0; i < ns; ++i)
                    sum += row[i] * s[i];
                next[(size_t) r] = sum;
            }
            std::copy (next.begin(), next.end(), s);
            gain += gainStep;
            io[n] = (float) (y * gain);
        }
        side.lastInput[(size_t) ch] = u;

        // Nothing left ringing: let the states settle at exactly zero rather than as denormals
        bool tiny = std::abs (u) < 1e-20;
        for (int i = 0; i < ns && tiny; ++i)
            tiny = std::abs (s[i]) < 1e-20;
        if (tiny)
            std::fill (s, s + ns, 0.0);
    }

    double sampleRate = 48000.0;
    int channels = 1;
    Controls target;
    std::array<Side, 2> sides;
    int current = 0;
    int untilUpdate = 0;           // samples until the controls are next followed
    double fade = 1.0, fadeStep = 0.0;
    std::array<double, numBands> marks {};     // the sliders as they glide, in dB as marked
    double glide = 1.0;
    double level = 0.0, levelGain = 1.0, levelStep = 0.0;
};
}
