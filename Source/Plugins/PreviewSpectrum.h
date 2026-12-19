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
#include <cmath>
#include <complex>
#include <initializer_list>
#include <cstdint>
#include <vector>

/**
    For the effect windows' pictures of a spectrum: a steady pink noise to play through an effect,
    and the level in bands spaced evenly in log frequency, so pink noise reads flat.
*/
namespace PreviewSpectrum
{
constexpr double lowHz = 50.0, highHz = 20000.0;
constexpr int frameLength = 16384;

/** Pink noise (equal energy per octave) at rmsDb dBFS, the same every time. */
inline std::vector<float> pinkNoise (int length, double rmsDb)
{
    std::vector<double> x ((size_t) std::max (0, length));
    std::uint32_t state = 0x2545f491u;
    double b0 = 0.0, b1 = 0.0, b2 = 0.0, b3 = 0.0, b4 = 0.0, b5 = 0.0, b6 = 0.0;
    double sum = 0.0;
    for (auto& v : x)
    {
        // Paul Kellet's filter, on white noise
        state = state * 1664525u + 1013904223u;
        const double white = (double) (state >> 8) / 8388608.0 - 1.0;
        b0 = 0.99886 * b0 + white * 0.0555179;
        b1 = 0.99332 * b1 + white * 0.0750759;
        b2 = 0.96900 * b2 + white * 0.1538520;
        b3 = 0.86650 * b3 + white * 0.3104856;
        b4 = 0.55000 * b4 + white * 0.5329522;
        b5 = -0.7616 * b5 - white * 0.0168980;
        v = b0 + b1 + b2 + b3 + b4 + b5 + b6 + white * 0.5362;
        b6 = white * 0.115926;
        sum += v * v;
    }
    const double scale = std::pow (10.0, rmsDb / 20.0) / std::sqrt (std::max (1e-30, sum / (double) std::max<size_t> (1, x.size())));
    std::vector<float> out (x.size());
    for (size_t n = 0; n < x.size(); ++n)
        out[n] = (float) (x[n] * scale);
    return out;
}

inline void fft (std::vector<std::complex<double>>& a)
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
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double angle = -2.0 * 3.14159265358979323846 / (double) len;
        const std::complex<double> step (std::cos (angle), std::sin (angle));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= step;
            }
        }
    }
}

/** The level, in dB, in each of `points` bands from lowHz to highHz, spaced evenly in log
    frequency and `octaves` wide (wider than their spacing smooths the noise's grain): the power
    in each band, averaged over Hann-windowed frames of the signal from `start`, per octave. */
inline std::vector<float> bandLevels (const std::vector<float>& signal, size_t start, double sampleRate, int points,
                                      double octaves = 1.0 / 3.0)
{
    std::vector<double> power (frameLength / 2 + 1, 0.0);
    int frames = 0;
    std::vector<std::complex<double>> a (frameLength);
    for (size_t at = start; at + frameLength <= signal.size(); at += frameLength / 2, ++frames)
    {
        for (int n = 0; n < frameLength; ++n)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * n / frameLength);
            a[(size_t) n] = { w * signal[at + (size_t) n], 0.0 };
        }
        fft (a);
        for (size_t k = 0; k < power.size(); ++k)
            power[k] += std::norm (a[k]);
    }

    std::vector<float> levels ((size_t) std::max (0, points), -120.0f);   // emptyDb
    if (frames == 0 || points <= 0)
        return levels;
    const double binHz = sampleRate / frameLength, span = std::log2 (highHz / lowHz);
    for (int i = 0; i < points; ++i)
    {
        const double centre = lowHz * std::pow (2.0, span * (i + 0.5) / points);
        const double from = centre / std::pow (2.0, 0.5 * octaves), to = centre * std::pow (2.0, 0.5 * octaves);
        if (to > 0.5 * sampleRate)   // past what the rate holds: nothing
            continue;
        double sum = 0.0;
        for (auto k = (size_t) std::ceil (from / binHz); k <= (size_t) std::floor (to / binHz) && k < power.size(); ++k)
            sum += power[k];
        if (sum <= 0.0)   // narrower than a bin: the nearest one
            sum = power[std::min (power.size() - 1, (size_t) std::lround (centre / binHz))] * (to - from) / binHz;
        const double perOctave = sum / (frames * std::log2 (to / from));
        levels[(size_t) i] = (float) (10.0 * std::log10 (perOctave + 1e-30));
    }
    return levels;
}
/** Levels relative to a reference's average, so the reference reads 0 dB: empty bands stay empty. */
constexpr float emptyDb = -120.0f;

inline void relativeTo (const std::vector<float>& reference, std::initializer_list<std::vector<float>*> lines)
{
    double sum = 0.0;
    int count = 0;
    for (auto v : reference)
        if (v > emptyDb)
        {
            sum += v;
            ++count;
        }
    const float mean = count > 0 ? (float) (sum / count) : 0.0f;
    for (auto* line : lines)
        for (auto& v : *line)
            if (v > emptyDb)
                v -= mean;
}
} // namespace PreviewSpectrum
