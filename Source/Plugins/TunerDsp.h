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
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <vector>

/**
    The Tuner's pitch detection, free of JUCE so tests/tuner-dsp can check it on its own.

    Two stages, both on the input decimated to 16 kHz or a little more:

    - Which note: YIN's cumulative mean normalised difference function, on a long window (for
      notes down to 26 Hz) and a short one (for a quick lock on higher notes). Every dip is kept
      as a candidate, weighted as probabilistic YIN does, and a hidden Markov model over 20-cent
      bins picks the path through them a few frames late, so one frame's octave error doesn't
      reach the display.
    - How far off: the note's partials are each heterodyned to near DC and low-passed, and each
      partial's frequency is the slope of its phase, fitted by weighted least squares. Partials of
      a stiff string run sharp (f_k = k f0 sqrt(1 + B k^2)), so B is fitted from them and each
      partial's estimate of the first partial is corrected by it. The longer a note is held, the
      longer the fit's window and the finer the reading.

    The reading is of the first partial, the string's fundamental, as tuners read.
*/
namespace TunerDsp
{
constexpr double pi = 3.14159265358979323846;
constexpr double lowestHz = 26.0;          // Below A0 (27.5 Hz), for a 5-string bass dropped to A
constexpr double highestHz = 4500.0;       // Above C8 (4186 Hz)
constexpr double minimumAnalysisRate = 16000.0;
constexpr double hopSeconds = 0.005;
constexpr double inTuneCents = 1.0;
constexpr double holdSeconds = 3.0;
constexpr int maxPartials = 8;

/** A strobe band's turns a second for a reading 1 cent off, the same for every note: one
    segment a second, so a fraction of a cent shows as a drift. */
constexpr double strobeTurnsPerSecondPerCent = 1.0;

inline double centsBetween (double hz, double referenceHz) { return 1200.0 * std::log2 (hz / referenceHz); }
inline double midiToHz (double midi, double a4) { return a4 * std::pow (2.0, (midi - 69.0) / 12.0); }
inline double hzToMidi (double hz, double a4) { return 69.0 + 12.0 * std::log2 (hz / a4); }

//==============================================================================
/** Note names, sharps or flats, and parsing them back. */
inline std::string noteName (int midi, bool flats = false)
{
    static const char* sharpNames[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* flatNames[]  { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    const int pc = ((midi % 12) + 12) % 12;
    return flats ? flatNames[pc] : sharpNames[pc];
}

inline int noteOctave (int midi) { return (int) std::floor (midi / 12.0) - 1; }

/** "E2", "F#3", "Bb1", optionally with cents: "E2+1.5", "G3-2". Returns false if it isn't one. */
inline bool parseNote (const std::string& text, int& midi, double& cents)
{
    size_t i = 0;
    while (i < text.size() && text[i] == ' ') ++i;
    if (i >= text.size()) return false;

    static const int letters[] { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
    const char c = (char) std::toupper ((unsigned char) text[i]);
    if (c < 'A' || c > 'G') return false;
    int pc = letters[c - 'A'];
    ++i;

    if (i < text.size() && (text[i] == '#' || text[i] == 'b'))
    {
        pc += text[i] == '#' ? 1 : -1;
        ++i;
    }

    bool negative = false;
    if (i < text.size() && text[i] == '-' && i + 1 < text.size() && std::isdigit ((unsigned char) text[i + 1])
        && (i + 2 >= text.size() || ! std::isdigit ((unsigned char) text[i + 2])))
    {
        // "-1" as an octave, only straight after the letter: C-1
        negative = true;
        ++i;
    }

    if (i >= text.size() || ! std::isdigit ((unsigned char) text[i])) return false;
    int octave = 0;
    while (i < text.size() && std::isdigit ((unsigned char) text[i]))
    {
        octave = octave * 10 + (text[i++] - '0');
        if (octave > 20) return false;     // Before it could overflow; MIDI ends at octave 9
    }
    if (negative) octave = -octave;

    midi = (octave + 1) * 12 + pc;
    cents = 0.0;

    if (i < text.size() && (text[i] == '+' || text[i] == '-'))
    {
        const double sign = text[i] == '-' ? -1.0 : 1.0;
        const auto rest = text.substr (i + 1);

        // Plain digits with at most one point: no second sign, space or exponent, which strtod
        // would take ("E2--5", "E2+ 5", "E2+1e2")
        size_t digits = 0, points = 0, length = 0;
        for (; length < rest.size() && (std::isdigit ((unsigned char) rest[length]) || rest[length] == '.'); ++length)
            (rest[length] == '.' ? points : digits)++;
        if (digits == 0 || points > 1) return false;

        const double value = std::strtod (rest.substr (0, length).c_str(), nullptr);
        if (! std::isfinite (value) || std::abs (value) > 1200.0) return false;
        cents = sign * value;
        i += 1 + length;
    }

    while (i < text.size() && text[i] == ' ') ++i;
    return i == text.size() && midi >= 0 && midi <= 127;
}

//==============================================================================
/** Instruments and their tunings: each string's note, lowest first. */
struct Instrument
{
    const char* group;
    const char* name;
    std::vector<int> strings;
};

inline const std::vector<Instrument>& instruments()
{
    static const std::vector<Instrument> list {
        { "Guitar", "Standard",          { 40, 45, 50, 55, 59, 64 } },
        { "Guitar", "Half Step Down",    { 39, 44, 49, 54, 58, 63 } },
        { "Guitar", "D Standard",        { 38, 43, 48, 53, 57, 62 } },
        { "Guitar", "Drop D",            { 38, 45, 50, 55, 59, 64 } },
        { "Guitar", "Drop C",            { 36, 43, 48, 53, 57, 62 } },
        { "Guitar", "DADGAD",            { 38, 45, 50, 55, 57, 62 } },
        { "Guitar", "Open G",            { 38, 43, 50, 55, 59, 62 } },
        { "Guitar", "Open D",            { 38, 45, 50, 54, 57, 62 } },
        { "Guitar", "Open E",            { 40, 47, 52, 56, 59, 64 } },
        { "7-String Guitar", "Standard", { 35, 40, 45, 50, 55, 59, 64 } },
        { "7-String Guitar", "Drop A",   { 33, 40, 45, 50, 55, 59, 64 } },
        { "Bass", "4-String",            { 28, 33, 38, 43 } },
        { "Bass", "4-String Drop D",     { 26, 33, 38, 43 } },
        { "Bass", "5-String",            { 23, 28, 33, 38, 43 } },
        { "Bass", "5-String Drop A",     { 21, 28, 33, 38, 43 } },
        { "Bass", "6-String",            { 23, 28, 33, 38, 43, 48 } },
        { "Ukulele", "Standard",         { 67, 60, 64, 69 } },
        { "Ukulele", "Low G",            { 55, 60, 64, 69 } },
        { "Violin", "Standard",          { 55, 62, 69, 76 } },
        { "Viola", "Standard",           { 48, 55, 62, 69 } },
        { "Cello", "Standard",           { 36, 43, 50, 57 } },
        { "Mandolin", "Standard",        { 55, 62, 69, 76 } },
    };
    return list;
}

//==============================================================================
/** Temperaments, as each pitch class's offset from equal temperament in cents, with C as the root. */
struct Temperament
{
    const char* name;
    std::array<double, 12> cents;
};

inline const std::vector<Temperament>& temperaments()
{
    static const std::vector<Temperament> list {
        { "Equal",                   { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
        // 5-limit: 1/1 16/15 9/8 6/5 5/4 4/3 45/32 3/2 8/5 5/3 16/9 15/8
        { "Just",                    { 0, 11.731, 3.910, 15.641, -13.686, -1.955, -9.776, 1.955, 13.686, -15.641, -3.910, -11.731 } },
        // Fifths from Eb to G#, each 1/4 syntonic comma narrow
        { "Quarter-Comma Meantone",  { 0, -23.950, -6.843, 10.265, -13.686, 3.422, -20.529, -3.422, -27.373, -10.265, 6.843, -17.108 } },
        { "Werckmeister III",        { 0, -9.775, -7.820, -5.865, -9.775, -1.955, -11.730, -3.910, -7.820, -11.730, -3.910, -7.820 } },
        // F to B tempered by 1/6 Pythagorean comma, the rest pure
        { "Vallotti",                { 0, -5.865, -3.910, -1.955, -7.820, 1.955, -7.820, -1.955, -3.910, -5.865, 0.0, -9.775 } },
        // Pure fifths from Eb to G#
        { "Pythagorean",             { 0, 13.685, 3.910, -5.865, 7.820, -1.955, 11.730, 1.955, 15.640, 5.865, -3.910, 9.775 } },
    };
    return list;
}

//==============================================================================
/** What the reading is measured against. */
struct Targets
{
    struct String { int midi = 40; double cents = 0.0; };

    double a4 = 440.0;
    std::array<double, 12> pitchClassCents {};   // The temperament, rotated to its root
    std::vector<String> strings;                 // Empty for chromatic
    int pinnedString = -1;                       // Measured against this string only

    /** The temperament's offsets with its root on the given pitch class. */
    void setTemperament (int index, int root)
    {
        const auto& t = temperaments()[(size_t) std::clamp (index, 0, (int) temperaments().size() - 1)];
        for (int pc = 0; pc < 12; ++pc)
            pitchClassCents[(size_t) pc] = t.cents[(size_t) (((pc - root) % 12 + 12) % 12)];
    }

    double noteHz (int midi) const
    {
        return midiToHz (midi + pitchClassCents[(size_t) (((midi % 12) + 12) % 12)] / 100.0, a4);
    }

    double stringHz (int index) const
    {
        const auto& s = strings[(size_t) index];
        return noteHz (s.midi) * std::pow (2.0, s.cents / 1200.0);
    }
};

//==============================================================================
struct Biquad
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double s1 = 0.0, s2 = 0.0;

    double process (double x) noexcept
    {
        const double y = b0 * x + s1;
        s1 = b1 * x - a1 * y + s2;
        s2 = b2 * x - a2 * y;
        return y;
    }

    void clear() noexcept { s1 = s2 = 0.0; }

    /** The group delay at DC, in samples (low-pass only). */
    double dcDelay() const noexcept
    {
        return (b1 + 2.0 * b2) / (b0 + b1 + b2) - (a1 + 2.0 * a2) / (1.0 + a1 + a2);
    }

    static Biquad make (bool lowPass, double hz, double rate, double q)
    {
        const double w = 2.0 * pi * hz / rate, c = std::cos (w), alpha = std::sin (w) / (2.0 * q);
        const double a0 = 1.0 + alpha;
        Biquad f;
        if (lowPass)
        {
            f.b0 = (1.0 - c) * 0.5 / a0;
            f.b1 = (1.0 - c) / a0;
        }
        else
        {
            f.b0 = (1.0 + c) * 0.5 / a0;
            f.b1 = -(1.0 + c) / a0;
        }
        f.b2 = f.b0;
        f.a1 = -2.0 * c / a0;
        f.a2 = (1.0 - alpha) / a0;
        return f;
    }
};

/** A Butterworth low-pass of an even order, as biquads. */
inline std::vector<Biquad> butterworthLowPass (int order, double hz, double rate)
{
    std::vector<Biquad> sections;
    for (int k = 1; k <= order / 2; ++k)
        sections.push_back (Biquad::make (true, hz, rate, 1.0 / (2.0 * std::cos ((2 * k - 1) * pi / (2.0 * order)))));
    return sections;
}

//==============================================================================
/** A radix-2 complex FFT. */
class Fft
{
public:
    void prepare (int newSize)
    {
        size = newSize;
        twiddles.resize ((size_t) size / 2);
        for (int i = 0; i < size / 2; ++i)
            twiddles[(size_t) i] = std::polar (1.0, -2.0 * pi * i / size);

        reversed.resize ((size_t) size);
        int bits = 0;
        while ((1 << bits) < size) ++bits;
        for (int i = 0; i < size; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            reversed[(size_t) i] = r;
        }
    }

    int getSize() const noexcept { return size; }

    void forward (std::complex<double>* data) const noexcept
    {
        for (int i = 0; i < size; ++i)
            if (i < reversed[(size_t) i])
                std::swap (data[i], data[reversed[(size_t) i]]);

        for (int length = 2; length <= size; length <<= 1)
        {
            const int half = length / 2, step = size / length;
            for (int start = 0; start < size; start += length)
                for (int j = 0; j < half; ++j)
                {
                    const auto t = twiddles[(size_t) (j * step)] * data[start + j + half];
                    data[start + j + half] = data[start + j] - t;
                    data[start + j] += t;
                }
        }
    }

    void inverse (std::complex<double>* data) const noexcept
    {
        for (int i = 0; i < size; ++i) data[i] = std::conj (data[i]);
        forward (data);
        const double scale = 1.0 / size;
        for (int i = 0; i < size; ++i) data[i] = std::conj (data[i]) * scale;
    }

private:
    int size = 0;
    std::vector<std::complex<double>> twiddles;
    std::vector<int> reversed;
};

//==============================================================================
/** YIN's cumulative mean normalised difference function and its dips. */
class Yin
{
public:
    struct Dip { double lag = 0.0, value = 1.0; };

    void prepare (int newWindow, int newMinLag, int newMaxLag)
    {
        window = newWindow;
        minLag = std::max (2, newMinLag);
        maxLag = newMaxLag;
        int n = 1;
        while (n < window + maxLag + 1) n <<= 1;
        fft.prepare (n);
        a.assign ((size_t) n, {});
        b.assign ((size_t) n, {});
        energy.assign ((size_t) (window + maxLag + 1), 0.0);
        difference.assign ((size_t) maxLag + 1, 0.0);
        cmndf.assign ((size_t) maxLag + 1, 1.0);
        dips.reserve ((size_t) std::max (0, maxLag - minLag) / 2 + 2);   // every other lag, at most: noise has hundreds
    }

    int span() const noexcept { return window + maxLag; }

    /** Looks for weak fundamentals in notes whose period is at least this long, in samples. */
    void setWeakFundamentalLag (double lag) noexcept { weakFundamentalLag = lag; }
    int getMaxLag() const noexcept { return maxLag; }

    /** x holds span() samples, oldest first. */
    void analyse (const double* x)
    {
        const int n = fft.getSize();
        energy[0] = 0.0;
        for (int i = 0; i < span(); ++i)
            energy[(size_t) i + 1] = energy[(size_t) i] + x[i] * x[i];

        // Both real inputs in one complex transform, the window as the real part and the span as
        // the imaginary, split apart by their symmetry
        for (int i = 0; i < n; ++i)
            b[(size_t) i] = { i < window ? x[i] : 0.0, i < span() ? x[i] : 0.0 };
        fft.forward (b.data());
        for (int k = 0; k < n; ++k)
        {
            const auto zk = b[(size_t) k], zn = std::conj (b[(size_t) ((n - k) % n)]);
            const auto windowSpectrum = 0.5 * (zk + zn);
            const auto spanSpectrum = std::complex<double> (0.0, -0.5) * (zk - zn);
            a[(size_t) k] = std::conj (windowSpectrum) * spanSpectrum;
        }
        fft.inverse (a.data());

        const double e0 = energy[(size_t) window];
        double sum = 0.0;
        difference[0] = 0.0;
        cmndf[0] = 1.0;
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            const double et = energy[(size_t) (tau + window)] - energy[(size_t) tau];
            const double d = std::max (0.0, e0 + et - 2.0 * a[(size_t) tau].real());
            difference[(size_t) tau] = d;
            sum += d;
            cmndf[(size_t) tau] = sum > 0.0 ? d * tau / sum : 1.0;
        }

        dips.clear();
        for (int tau = minLag; tau < maxLag; ++tau)
        {
            const double y0 = cmndf[(size_t) tau - 1], y1 = cmndf[(size_t) tau], y2 = cmndf[(size_t) tau + 1];
            if (! (y1 < y0 && y1 <= y2))
                continue;

            // The lag from a parabola through the raw difference, which is smoother than the
            // normalised one; the depth from the normalised one
            const double d0 = difference[(size_t) tau - 1], d1 = difference[(size_t) tau], d2 = difference[(size_t) tau + 1];
            const double curve = d0 - 2.0 * d1 + d2;
            double offset = curve > 0.0 ? 0.5 * (d0 - d2) / curve : 0.0;
            offset = std::clamp (offset, -0.5, 0.5);
            // The depth from a parabola through the normalised function, if its minimum lies
            // between the points; otherwise it overshoots, and the sample itself is the depth
            const double ycurve = y0 - 2.0 * y1 + y2;
            const double yoffset = ycurve > 0.0 ? 0.5 * (y0 - y2) / ycurve : 1.0;
            const double value = std::abs (yoffset) <= 0.5 ? std::max (0.0, y1 - 0.25 * (y0 - y2) * yoffset) : y1;
            dips.push_back ({ tau + offset, value });
        }

        // A period of a few samples falls between them, so its dip looks shallow beside the one
        // at a whole number of periods, which lands nearer a sample: a dip that short takes the
        // depth of its multiples
        for (auto& d : dips)
        {
            if (d.lag >= 16.0 || d.value >= 0.3)
                continue;
            for (const auto& other : dips)
                for (int m = 2; m <= 4; ++m)
                    if (std::abs (other.lag / (m * d.lag) - 1.0) < 0.02 && other.value < d.value)
                        d.value = other.value;
        }

        // A low note's weak fundamental: the waveform nearly repeats at half the period, so that
        // dip is shallow but under the threshold, while the period's own is far deeper. Passed
        // over, so the first dip under the threshold is the period. A note that repeats exactly
        // has as deep a dip at its period as at twice it, so this leaves it alone. Only for low
        // notes, where weak fundamentals are: higher up, something else ringing an octave down
        // would set it off
        for (auto& d : dips)
        {
            if (d.lag < 16.0 || d.value < 0.02 || 2.0 * d.lag < weakFundamentalLag)
                continue;
            for (const auto& other : dips)
                if (std::abs (other.lag / (2.0 * d.lag) - 1.0) < 0.03 && other.value < 0.5 * d.value)
                    d.value = std::max (d.value, 0.3);
        }
    }

    /** The first dip under a threshold, or null. */
    const Dip* firstBelow (double threshold) const noexcept
    {
        for (const auto& d : dips)
            if (d.value < threshold)
                return &d;
        return nullptr;
    }

    std::vector<Dip> dips;

private:
    int window = 0, minLag = 2, maxLag = 0;
    double weakFundamentalLag = 0.0;
    Fft fft;
    std::vector<std::complex<double>> a, b;
    std::vector<double> energy, difference, cmndf;
};

/** The probability that each dip is the period, as probabilistic YIN gives it: over thresholds
    with a beta(2, 18) prior (mean 0.1), the first dip under each; with none under, the deepest
    dip takes a hundredth of that threshold's weight. */
struct Candidate { double hz = 0.0, probability = 0.0, value = 1.0; };

inline void candidateProbabilities (const std::vector<Yin::Dip>& dips, double rate, std::vector<Candidate>& out)
{
    static const std::array<double, 100> weights = []
    {
        std::array<double, 100> w {};
        double total = 0.0;
        for (int i = 0; i < 100; ++i)
        {
            const double s = 0.01 * (i + 1);
            w[(size_t) i] = s * std::pow (1.0 - s, 17.0);
            total += w[(size_t) i];
        }
        for (auto& x : w) x /= total;
        return w;
    }();

    out.clear();
    if (dips.empty())
        return;

    for (const auto& d : dips)
        out.push_back ({ rate / d.lag, 0.0, d.value });

    size_t deepest = 0;
    for (size_t i = 1; i < dips.size(); ++i)
        if (dips[i].value < dips[deepest].value)
            deepest = i;

    for (int i = 0; i < 100; ++i)
    {
        const double s = 0.01 * (i + 1);
        bool found = false;
        for (size_t j = 0; j < dips.size(); ++j)
            if (dips[j].value < s)
            {
                out[j].probability += weights[(size_t) i];
                found = true;
                break;
            }
        if (! found)
            out[deepest].probability += 0.01 * weights[(size_t) i];
    }

    out.erase (std::remove_if (out.begin(), out.end(), [] (const Candidate& c) { return c.probability <= 0.0; }), out.end());
}

//==============================================================================
/**
    A hidden Markov model over 20-cent pitch bins and one unvoiced state, decoded by Viterbi with
    a fixed lag: each frame's decision is made `lag` frames later, from the best path through
    the frames since. Moving a few bins is cheap; any other jump, an octave included, costs as
    much as several frames of contrary evidence.
*/
class NoteTracker
{
public:
    static constexpr double binCents = 20.0;
    static constexpr int band = 12;        // Bins a frame's pitch moves without a jump (240 cents)
    static constexpr int lag = 2;

    void prepare()
    {
        bins = (int) std::ceil (centsBetween (highestHz, lowestHz) / binCents) + 1;
        delta.assign ((size_t) bins + 1, 0.0);
        next.assign ((size_t) bins + 1, 0.0);
        observation.assign ((size_t) bins, 0.0);
        for (auto& p : backPointers) p.assign ((size_t) bins + 1, 0);
        for (auto& c : frames) c.clear();

        double total = 0.0;
        for (int d = -band; d <= band; ++d) total += band + 1 - std::abs (d);
        for (int d = -band; d <= band; ++d)
            logBand[(size_t) (d + band)] = std::log (stayVoiced * (1.0 - jump) * (band + 1 - std::abs (d)) / total);
        logJump = std::log (stayVoiced * jump / bins);
        logVoicedToUnvoiced = std::log (1.0 - stayVoiced);
        logUnvoicedToVoiced = std::log (turnOn / bins);
        logStayUnvoiced = std::log (1.0 - turnOn);
        reset();
    }

    void reset()
    {
        std::fill (delta.begin(), delta.end(), -1.0e9);
        delta[(size_t) bins] = 0.0;
        count = 0;
    }

    int binOf (double hz) const noexcept
    {
        return std::clamp ((int) std::lround (centsBetween (hz, lowestHz) / binCents), 0, bins - 1);
    }

    double hzOfBin (int bin) const noexcept { return lowestHz * std::pow (2.0, bin * binCents / 1200.0); }

    /** Adds a frame's candidates. Afterwards, decided() says whether a frame `lag` back is decided,
        and voiced() and hz() what was decided for it. */
    void step (const std::vector<Candidate>& candidates)
    {
        std::fill (observation.begin(), observation.end(), 0.0);
        double total = 0.0;
        for (const auto& c : candidates)
        {
            if (c.hz < lowestHz * 0.99 || c.hz > highestHz * 1.01) continue;
            observation[(size_t) binOf (c.hz)] += c.probability;
            total += c.probability;
        }

        const double logUnvoiced = std::log (std::max (1.0e-9, 1.0 - std::min (total, 1.0)));

        double best = -1.0e300;
        int bestBin = 0;
        for (int i = 0; i < bins; ++i)
            if (delta[(size_t) i] > best) { best = delta[(size_t) i]; bestBin = i; }

        const double unvoiced = delta[(size_t) bins];
        auto& back = backPointers[(size_t) (count % (lag + 1))];

        for (int j = 0; j < bins; ++j)
        {
            double value = best + logJump;
            int from = bestBin;

            const int lo = std::max (0, j - band), hi = std::min (bins - 1, j + band);
            for (int i = lo; i <= hi; ++i)
            {
                const double v = delta[(size_t) i] + logBand[(size_t) (j - i + band)];
                if (v > value) { value = v; from = i; }
            }

            if (unvoiced + logUnvoicedToVoiced > value)
            {
                value = unvoiced + logUnvoicedToVoiced;
                from = bins;
            }

            next[(size_t) j] = value + std::log (std::max (1.0e-9, observation[(size_t) j]));
            back[(size_t) j] = from;
        }

        if (unvoiced + logStayUnvoiced >= best + logVoicedToUnvoiced)
        {
            next[(size_t) bins] = unvoiced + logStayUnvoiced + logUnvoiced;
            back[(size_t) bins] = bins;
        }
        else
        {
            next[(size_t) bins] = best + logVoicedToUnvoiced + logUnvoiced;
            back[(size_t) bins] = bestBin;
        }

        double top = -1.0e300;
        int state = bins;
        for (int s = 0; s <= bins; ++s)
            if (next[(size_t) s] > top) { top = next[(size_t) s]; state = s; }
        for (int s = 0; s <= bins; ++s)
            delta[(size_t) s] = next[(size_t) s] - top;

        frames[(size_t) (count % (lag + 1))] = candidates;
        ++count;

        // Back through the frames since the one being decided
        if (count > lag)
        {
            for (int k = 0; k < lag; ++k)
                state = backPointers[(size_t) ((count - 1 - k) % (lag + 1))][(size_t) state];

            decidedState = state;
            const auto& decidedFrame = frames[(size_t) ((count - 1 - lag) % (lag + 1))];
            decidedHz = 0.0;

            if (state < bins)
            {
                // That frame's candidate in or beside the bin, else the bin's own pitch
                double bestProbability = 0.0;
                for (const auto& c : decidedFrame)
                    if (std::abs (binOf (c.hz) - state) <= 2 && c.probability > bestProbability)
                    {
                        bestProbability = c.probability;
                        decidedHz = c.hz;
                    }
                if (decidedHz <= 0.0)
                    decidedHz = hzOfBin (state);
            }
        }
    }

    bool decided() const noexcept { return count > lag; }
    bool voiced() const noexcept { return decided() && decidedState < bins; }
    double hz() const noexcept { return decidedHz; }

private:
    static constexpr double stayVoiced = 0.99, jump = 0.02, turnOn = 0.05;

    int bins = 0;
    std::vector<double> delta, next, observation;
    std::array<std::vector<int>, lag + 1> backPointers;
    std::array<std::vector<Candidate>, lag + 1> frames;
    std::array<double, 2 * band + 1> logBand {};
    double logJump = 0.0, logVoicedToUnvoiced = 0.0, logUnvoicedToVoiced = 0.0, logStayUnvoiced = 0.0;
    long long count = 0;
    int decidedState = 0;
    double decidedHz = 0.0;
};

//==============================================================================
/** A line fitted by weighted least squares, and its slope's standard error. */
struct LineFit
{
    double slope = 0.0, sigma = std::numeric_limits<double>::infinity();
    bool ok = false;
};

struct PhasePoint { double t = 0.0, phase = 0.0, weight = 0.0; };

/** Fits phase against time, over the points from `from` on. `bandwidthHz` limits how many of the
    points count as independent, since the low-pass correlates neighbouring ones. */
template <typename Points>
LineFit fitPhase (const Points& points, int first, int count, double bandwidthHz)
{
    LineFit fit;
    if (count < 4)
        return fit;

    double sw = 0.0, st = 0.0, sp = 0.0, sww = 0.0;
    for (int i = 0; i < count; ++i)
    {
        const auto& p = points[(size_t) (first + i)];
        sw += p.weight;
        st += p.weight * p.t;
        sp += p.weight * p.phase;
        sww += p.weight * p.weight;
    }
    if (sw <= 0.0)
        return fit;

    const double mt = st / sw, mp = sp / sw;
    double stt = 0.0, stp = 0.0;
    for (int i = 0; i < count; ++i)
    {
        const auto& p = points[(size_t) (first + i)];
        stt += p.weight * (p.t - mt) * (p.t - mt);
        stp += p.weight * (p.t - mt) * (p.phase - mp);
    }
    if (stt <= 0.0)
        return fit;

    fit.slope = stp / stt;

    double residual = 0.0;
    for (int i = 0; i < count; ++i)
    {
        const auto& p = points[(size_t) (first + i)];
        const double r = p.phase - mp - fit.slope * (p.t - mt);
        residual += p.weight * r * r;
    }
    residual /= sw;

    const double span = points[(size_t) (first + count - 1)].t - points[(size_t) first].t;
    const double independent = std::min ((sw * sw) / sww, 1.0 + 2.0 * bandwidthHz * span);
    const double spread = stt / sw;
    fit.sigma = std::sqrt (residual / (spread * std::max (1.0, independent - 2.0))) + 1.0e-9;
    fit.ok = true;
    return fit;
}

//==============================================================================
/** Each partial's frequency, and the first partial and inharmonicity worked out from them. */
struct PartialEstimate
{
    int k = 1;
    double hz = 0.0, sigma = 0.0, magnitude = 0.0;
};

struct Combined
{
    double hz = 0.0, sigma = std::numeric_limits<double>::infinity();
    double inharmonicity = 0.0, inharmonicitySigma = 0.0;
    bool fitted = false;   // B came from this note's own partials
    int used = 0;
};

inline Combined combinePartials (const std::vector<PartialEstimate>& partials, double knownB, bool haveKnownB)
{
    Combined result;
    double strongest = 0.0;
    for (const auto& p : partials)
        strongest = std::max (strongest, p.magnitude);
    if (strongest <= 0.0)
        return result;

    std::vector<PartialEstimate> used;
    for (const auto& p : partials)
        if (p.magnitude >= 0.03 * strongest && std::isfinite (p.sigma) && p.hz > 0.0)
            used.push_back (p);
    if (used.empty())
        return result;

    double b = haveKnownB ? knownB : 0.0;
    double sigmaB = haveKnownB ? 3.0e-5 : 2.0e-4;

    if (used.size() >= 3)
    {
        // (f_k / k)^2 = f0^2 + f0^2 B k^2: a line in k^2
        double sw = 0.0, sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0;
        for (const auto& p : used)
        {
            const double f = p.hz / p.k, y = f * f, x = (double) p.k * p.k;
            const double sy1 = 2.0 * f * p.sigma / p.k;
            const double w = 1.0 / (sy1 * sy1 + 1.0e-12);
            sw += w; sx += w * x; sy += w * y; sxx += w * x * x; sxy += w * x * y;
        }
        const double det = sw * sxx - sx * sx;
        if (det > 0.0)
        {
            const double slope = (sw * sxy - sx * sy) / det;
            const double intercept = (sy - slope * sx) / sw;
            if (intercept > 0.0)
            {
                b = std::clamp (slope / intercept, 0.0, 2.0e-3);
                sigmaB = std::max (std::sqrt (sw / det) / intercept, 2.0e-6);
                result.fitted = true;
            }
        }
    }

    double sum = 0.0, weights = 0.0;
    for (const auto& p : used)
    {
        const double k2 = (double) p.k * p.k;
        const double f1 = p.hz / p.k * std::sqrt ((1.0 + b) / (1.0 + b * k2));
        const double model = f1 * 0.5 * (k2 - 1.0) * sigmaB;
        const double s = p.sigma / p.k;
        const double w = 1.0 / (s * s + model * model + 1.0e-18);
        sum += w * f1;
        weights += w;
    }

    result.hz = sum / weights;
    result.sigma = 1.0 / std::sqrt (weights);
    result.inharmonicity = b;
    result.inharmonicitySigma = sigmaB;
    result.used = (int) used.size();
    return result;
}

//==============================================================================
/** What the tuner reads. */
struct Reading
{
    enum class State { none, settling, steady, held };

    State state = State::none;
    double hz = 0.0;                // The first partial
    double sigmaCents = 99.0;       // The reading's standard error
    int note = -1;                  // The target's note (MIDI), whether chromatic or a string's
    int string = -1;                // Which string, with an instrument picked
    double targetHz = 0.0;
    double cents = 0.0;             // From the target
    double peakCents = 0.0;         // Furthest from the target while the note settled, signed
    double inharmonicity = 0.0;
    bool inharmonicityMeasured = false;
    double levelDb = -200.0;
    double heldSeconds = 0.0;
    double strobeTurns = 0.0;       // The strobe's position, 0 to 1: still in tune, turning with the cents
    float fundamentalLevel = 0.0f;  // The first partial's, 0 to 1, relative to the strongest
    double time = 0.0;              // Seconds of input analysed

    bool isActive() const noexcept { return state == State::settling || state == State::steady; }
    bool isShown() const noexcept { return state != State::none; }
    bool isInTune() const noexcept { return state == State::steady && std::abs (cents) <= inTuneCents; }
};

//==============================================================================
/** The intonation check: the open string, then the same string fretted at the 12th fret, which
    should be an octave above it. */
struct IntonationCheck
{
    int step = 0;                 // 0 waiting for the open string, 1 for the fretted note, 2 done
    double openHz = 0.0, frettedHz = 0.0;

    /** The fretted note's cents from an octave above the open string. */
    double offsetCents() const { return centsBetween (frettedHz, 2.0 * openHz); }

    /** Takes a steady note: the open string, or the fretted one an octave above it. Any other note
        is taken as another string's open note, so it can't get stuck waiting. */
    void take (double hz)
    {
        if (step > 0 && std::abs (centsBetween (hz, 2.0 * openHz)) < 100.0)
        {
            frettedHz = hz;     // Again, after moving the saddle, measures it again
            step = 2;
            return;
        }

        openHz = hz;
        frettedHz = 0.0;
        step = 1;
    }
};

//==============================================================================
/** Waits for a reading that holds still, and gives its average: for Learn and the intonation check. */
class SteadyCapture
{
public:
    void reset() { holding = 0.0; sum = 0.0; count = 0; }

    /** Feeds a reading, `seconds` after the last. Returns the average frequency once a steady
        reading has held for long enough, else 0. */
    double feed (const Reading& r, double seconds, double needed = 0.3, double maxSigmaCents = 0.3)
    {
        if (r.state != Reading::State::steady || r.sigmaCents > maxSigmaCents
            || (count > 0 && std::abs (centsBetween (r.hz, sum / count)) > 3.0))
        {
            reset();
            if (r.state != Reading::State::steady || r.sigmaCents > maxSigmaCents)
                return 0.0;
        }

        sum += r.hz;
        ++count;
        holding += seconds;
        return holding >= needed ? sum / count : 0.0;
    }

private:
    double holding = 0.0, sum = 0.0;
    int count = 0;
};

//==============================================================================
/**
    The tuner: feed it the input, mono, and read what it hears. Not thread-safe: the node runs it
    on a thread of its own and copies the reading out.
*/
class Tuner
{
public:
    void prepare (double inputRate)
    {
        rate = inputRate > 0.0 ? inputRate : 48000.0;
        factor = std::max (1, (int) std::floor (rate / minimumAnalysisRate));
        analysisRate = rate / factor;

        antiAlias = factor > 1 ? butterworthLowPass (8, std::min (5500.0, 0.4 * analysisRate), rate) : std::vector<Biquad> {};
        highPass = Biquad::make (false, 20.0, analysisRate, 0.7071);

        hop = std::max (1, (int) std::lround (hopSeconds * analysisRate));
        pointInterval = std::max (1, (int) std::lround (analysisRate / pointRate));

        const int maxLag = (int) std::ceil (analysisRate / lowestHz);
        const int minLag = (int) std::floor (analysisRate / highestHz);
        // Each window as long as about two of the periods it looks for, so short ones lock fast
        yins[0].prepare ((int) std::lround (0.012 * analysisRate), minLag, (int) std::lround (0.010 * analysisRate));
        yins[1].prepare ((int) std::lround (0.024 * analysisRate), minLag, (int) std::lround (0.024 * analysisRate));
        yins[2].prepare (std::max (maxLag, (int) std::lround (0.045 * analysisRate)), minLag, maxLag);
        for (auto& y : yins)
            y.setWeakFundamentalLag (analysisRate / weakFundamentalBelowHz);

        historySize = 1;
        while (historySize < yins[2].span() + hop + 8) historySize <<= 1;
        history.assign ((size_t) historySize, 0.0);
        frame.assign ((size_t) yins[2].span(), 0.0);

        rotatorHistory.assign (rotatorHistorySize, 0.0);
        tracker.prepare();
        reset();
    }

    /** Starts afresh, forgetting what it's learnt of each note's string too. */
    void reset()
    {
        restart();
        knownB.clear();
    }

    /** Starts afresh, as after a gap in the input, but keeps each note's inharmonicity. */
    void restart()
    {
        for (auto& f : antiAlias) f.clear();
        highPass.clear();
        std::fill (history.begin(), history.end(), 0.0);
        written = 0;
        phaseInFactor = 0;
        sinceHop = 0;
        tracker.reset();
        floorDb = std::numeric_limits<double>::quiet_NaN();
        levels.fill (-200.0);
        levelIndex = 0;
        sinceOnset = 1.0e9;
        endSegment (false);
        reading = {};
        currentNote = -1;
        currentString = -1;
    }

    void setTargets (const Targets& newTargets)
    {
        targets = newTargets;
        currentNote = -1;
        currentString = -1;

        // A reading shown, held included, measured against the new targets at once, rather than
        // only at the next note
        if (reading.isShown() && reading.hz > 0.0)
        {
            chooseTarget (reading.hz);
            reading.cents = centsBetween (reading.hz, reading.targetHz);
        }
    }

    const Targets& getTargets() const noexcept { return targets; }

    void process (const float* input, int numSamples)
    {
        for (int n = 0; n < numSamples; ++n)
        {
            // A NaN or an infinity from upstream would stay in the filters and the floor for good
            double x = std::isfinite (input[n]) ? (double) input[n] : 0.0;
            for (auto& f : antiAlias)
                x = f.process (x);

            if (++phaseInFactor < factor)
                continue;
            phaseInFactor = 0;

            pushAnalysisSample (highPass.process (x));
        }
    }

    const Reading& getReading() const noexcept { return reading; }
    int debugSource = 0;
    const std::vector<Candidate>& debugCandidates() const noexcept { return candidates; }
    double getAnalysisRate() const noexcept { return analysisRate; }

private:
    //==========================================================================
    struct Partial
    {
        int k = 1;
        std::array<Biquad, 4> filters;   // Two sections, on the real part then the imaginary
        double unwrapped = 0.0, lastPhase = 0.0, magnitude = 0.0;
        bool started = false;
        std::vector<PhasePoint> points;  // A ring
        int pointCount = 0, pointWrite = 0;

        const PhasePoint& at (int i) const { return points[(size_t) ((pointWrite - pointCount + i + (int) points.size()) % (int) points.size())]; }
    };

    struct PointView
    {
        const Partial* p;
        const PhasePoint& operator[] (size_t i) const { return p->at ((int) i); }
    };

    static constexpr double pointRate = 400.0;      // Phase points a second
    static constexpr int pointCapacity = 256;       // 0.64 s of them
    static constexpr size_t rotatorHistorySize = 4096;
    static constexpr double shortWindow = 0.06, longWindow = 0.5;
    static constexpr double weakFundamentalBelowHz = 70.0;
    static constexpr double gateDb = 8.0, startDb = 20.0, absoluteFloorDb = -90.0, initialFloorDb = -60.0;

    //==========================================================================
    void pushAnalysisSample (double x)
    {
        history[(size_t) (written & (historySize - 1))] = x;
        ++written;

        if (segmentActive)
            runPartials (x);

        if (++sinceHop >= hop)
        {
            sinceHop = 0;
            analyseFrame();
        }
    }

    double now() const noexcept { return (double) written / analysisRate; }

    void copyLatest (int count)
    {
        for (int i = 0; i < count; ++i)
        {
            const long long index = written - count + i;
            frame[(size_t) i] = index < 0 ? 0.0 : history[(size_t) (index & (historySize - 1))];
        }
    }

    //==========================================================================
    void analyseFrame()
    {
        // Nothing until the long window has filled
        if (written < yins[2].span())
            return;

        // Level over the last 40 ms, longer than the lowest note's period so it doesn't wobble
        // with the waveform, and the noise floor under it
        const int levelSpan = (int) std::lround (0.04 * analysisRate);
        copyLatest (levelSpan);
        double energy = 0.0;
        for (int i = 0; i < levelSpan; ++i) energy += frame[(size_t) i] * frame[(size_t) i];
        const double levelDb = 10.0 * std::log10 (energy / levelSpan + 1.0e-20);
        updateFloor (levelDb);

        levels[(size_t) levelIndex] = levelDb;
        levelIndex = (levelIndex + 1) % (int) levels.size();
        // An attack: 6 dB over the last 60 ms's quietest, and over its loudest too, which a
        // ringing note's beating doesn't reach
        double recentMin = levelDb, recentMax = -200.0;
        for (int i = 1; i <= 12; ++i)
        {
            const double l = levels[(size_t) ((levelIndex - 1 - i + (int) levels.size()) % (int) levels.size())];
            recentMin = std::min (recentMin, l);
            recentMax = std::max (recentMax, l);
        }

        const bool open = levelDb > std::max (absoluteFloorDb, floorDb + gateDb);
        sinceOnset += hopSeconds;
        bool onset = false;
        if (open && levelDb - recentMin >= 6.0 && levelDb > recentMax + 2.0 && sinceOnset > 0.08)
        {
            onset = true;
            sinceOnset = 0.0;
        }

        // A note starts with an attack, or stands well clear of the floor. Steady hum does
        // neither, so it never starts one, and the floor rises to it
        const bool mayStart = sinceOnset < 0.1 || levelDb > floorDb + startDb;

        // Candidates: from the shortest window with a clear period well inside its range that no
        // longer window contradicts (a longer one that hasn't caught up with a new note has no
        // clear period yet); otherwise from the longest. The frames run newest first, so each
        // window holds the latest samples and looks back by the lag
        candidates.clear();
        debugSource = 0;
        if (open && (segmentActive || mayStart))
        {
            const int span = yins[2].span();
            copyLatest (span);
            std::reverse (frame.begin(), frame.begin() + span);
            for (auto& y : yins)
                y.analyse (frame.data());

            int chosen = 2;
            for (int i = 0; i < 2; ++i)
            {
                const auto* d = yins[(size_t) i].firstBelow (0.15);
                if (d == nullptr || d->lag > 0.6 * yins[(size_t) i].getMaxLag())
                    continue;

                bool contradicted = false;
                for (int j = i + 1; j < 3; ++j)
                    if (const auto* other = yins[(size_t) j].firstBelow (0.15))
                        contradicted = contradicted || std::abs (other->lag / d->lag - 1.0) > 0.03;

                if (! contradicted)
                {
                    chosen = i;
                    break;
                }
            }

            candidateProbabilities (yins[(size_t) chosen].dips, analysisRate, candidates);
            debugSource = chosen + 1;
        }

        tracker.step (candidates);

        reading.levelDb = levelDb;
        reading.time = now();

        if (tracker.decided())
            followNote (onset);

        updateReading();
    }

    void updateFloor (double levelDb)
    {
        if (std::isnan (floorDb))
        {
            floorDb = std::min (levelDb, initialFloorDb);
            levels.fill (levelDb);
            return;
        }

        // Down at once; up fast without a note, so steady hum becomes part of the floor, and only
        // slowly while one sounds. A note's own decay mustn't raise it: a long one would then end
        // further above the noise than a short one. Its end comes from the pitch no longer being
        // clear, about 8 dB above the noise however loud the note started or however long it rang
        if (levelDb < floorDb)
            floorDb = levelDb;
        else
            floorDb = std::min (levelDb, floorDb + (segmentActive ? 0.25 : 6.0) * hopSeconds);
    }

    //==========================================================================
    void followNote (bool onset)
    {
        if (! tracker.voiced())
        {
            if (segmentActive && ++unvoicedFrames >= 6)
                endSegment (true);
            return;
        }

        unvoicedFrames = 0;
        const double coarse = tracker.hz();

        if (! segmentActive)
        {
            startSegment (coarse);
            return;
        }

        // Another note: the tracker's moved well away from the one being followed. Not to one of
        // its harmonics, or under one, without a new attack: as a note dies its fundamental
        // can fade before its second partial, and the tracker follows that, but a string can't
        // leap an octave without being played again, so the same note's partials are followed on
        const double reference = hasShort ? shortHz : referenceHz;
        const double away = centsBetween (coarse, reference);
        if (std::abs (away) > 60.0 && ! (segmentAge() > 0.15 && ! onset && isHarmonicStep (away)))
        {
            if (++awayFrames >= 2)
            {
                startSegment (coarse);
                return;
            }
        }
        else
        {
            awayFrames = 0;
        }

        // Picked again: start afresh, on the same note
        if (onset && segmentAge() > 0.08)
            startSegment (hasShort ? shortHz : coarse);
    }

    double segmentAge() const noexcept { return now() - segmentStart; }

    /** Whether a pitch `cents` away is 2, 3 or 4 times as high or low, within 40 cents. */
    static bool isHarmonicStep (double cents) noexcept
    {
        for (const double k : { 2.0, 3.0, 4.0 })
        {
            const double step = 1200.0 * std::log2 (k);
            if (std::abs (std::abs (cents) - step) < 40.0)
                return true;
        }
        return false;
    }

    void startSegment (double hz)
    {
        const bool wasActive = segmentActive;
        segmentActive = true;
        segmentStart = now();
        referenceHz = hz;
        segmentHz = hz;
        unvoicedFrames = 0;
        awayFrames = 0;
        steady = false;
        steadyFor = 0.0;
        hasShort = false;
        hasLong = false;
        peakCents = 0.0;
        glide.clear();
        rotatorPhase = 0.0;

        const double top = std::min (5000.0, 0.4 * analysisRate);
        const int count = std::clamp ((int) std::floor (top / hz), 1, maxPartials);
        partials.assign ((size_t) count, {});

        bandwidth = std::clamp (0.3 * hz, 6.0, 100.0);
        settleTime = 1.5 / bandwidth + 0.01;
        auto sections = butterworthLowPass (4, bandwidth, analysisRate);
        filterDelay = sections[0].dcDelay() + sections[1].dcDelay();

        for (int i = 0; i < count; ++i)
        {
            auto& p = partials[(size_t) i];
            p.k = i + 1;
            p.filters = { sections[0], sections[1], sections[0], sections[1] };
            p.points.assign ((size_t) pointCapacity, {});
        }

        // The rotator's past, as if it had always run at this frequency, for the filters' delay
        rotatorStep = 2.0 * pi * hz / analysisRate;
        for (size_t i = 0; i < rotatorHistorySize; ++i)
            rotatorHistory[i] = -(double) (rotatorHistorySize - i) * rotatorStep;
        rotatorWrite = 0;
        sincePoint = 0;

        if (! wasActive || std::abs (centsBetween (hz, lastNoteHz)) > 60.0)
        {
            currentNote = -1;
            currentString = -1;
        }
        lastNoteHz = hz;
    }

    void endSegment (bool hold)
    {
        segmentActive = false;
        partials.clear();
        hasShort = hasLong = false;

        if (hold && reading.isActive())
        {
            reading.state = Reading::State::held;
            heldSince = now();
        }
    }

    //==========================================================================
    void runPartials (double x)
    {
        // The rotator's phase now, kept for looking back by the filters' delay
        rotatorPhase += rotatorStep;
        rotatorHistory[rotatorWrite] = rotatorPhase;
        rotatorWrite = (rotatorWrite + 1) % rotatorHistorySize;

        const bool takePoint = ++sincePoint >= pointInterval;
        if (takePoint)
            sincePoint = 0;

        for (auto& p : partials)
        {
            const double angle = p.k * rotatorPhase;
            double re = x * std::cos (angle), im = -x * std::sin (angle);
            re = p.filters[1].process (p.filters[0].process (re));
            im = p.filters[3].process (p.filters[2].process (im));

            if (! takePoint)
                continue;

            const double phase = std::atan2 (im, re);
            if (! p.started)
            {
                p.unwrapped = phase;
                p.started = true;
            }
            else
            {
                double d = phase - p.lastPhase;
                while (d > pi) d -= 2.0 * pi;
                while (d < -pi) d += 2.0 * pi;
                p.unwrapped += d;
            }
            p.lastPhase = phase;
            p.magnitude = std::sqrt (re * re + im * im);

            // The partial's own phase, at the time the filters' output stands for, less a
            // steady ramp at the segment's starting frequency to keep the numbers small
            const double t = now() - filterDelay / analysisRate;
            const double phaseAbsolute = p.k * rotatorAt (filterDelay) + p.unwrapped;
            const double ramp = 2.0 * pi * p.k * segmentHz * (t - segmentStart);
            p.points[(size_t) p.pointWrite] = { t - segmentStart, phaseAbsolute - ramp, p.magnitude * p.magnitude };
            p.pointWrite = (p.pointWrite + 1) % pointCapacity;
            p.pointCount = std::min (p.pointCount + 1, pointCapacity);
        }
    }

    /** The rotator's phase `samplesAgo` samples back, between the samples kept. */
    double rotatorAt (double samplesAgo) const noexcept
    {
        const double back = std::clamp (samplesAgo, 0.0, (double) rotatorHistorySize - 2.0);
        const int whole = (int) back;
        const double frac = back - whole;
        const auto index = [this] (int ago) { return rotatorHistory[(rotatorWrite + rotatorHistorySize - 1 - (size_t) ago) % rotatorHistorySize]; };
        return index (whole) + frac * (index (whole + 1) - index (whole));
    }

    //==========================================================================
    /** Each partial's frequency over the points since `since` (seconds into the segment). */
    std::vector<PartialEstimate> estimatePartials (double since) const
    {
        std::vector<PartialEstimate> out;
        for (const auto& p : partials)
        {
            if (p.pointCount < 4)
                continue;
            int first = 0;
            while (first < p.pointCount && p.at (first).t < since)
                ++first;
            const int count = p.pointCount - first;
            const auto fit = fitPhase (PointView { &p }, first, count, bandwidth);
            if (! fit.ok)
                continue;

            // The partial's magnitude over the window, its average, so a fading one counts less
            double magnitude = 0.0;
            for (int i = first; i < p.pointCount; ++i)
                magnitude += std::sqrt (p.at (i).weight);
            magnitude /= count;

            out.push_back ({ p.k, p.k * segmentHz + fit.slope / (2.0 * pi), fit.sigma / (2.0 * pi), magnitude });
        }
        return out;
    }

    void updatePartialReading()
    {
        if (! segmentActive || segmentAge() < settleTime + shortWindow)
            return;

        const double t = now() - segmentStart - filterDelay / analysisRate;
        const int note = (int) std::lround (hzToMidi (referenceHz, 440.0));
        const auto known = knownB.find (note);

        // The short window: for glides, and the reading while it settles
        const auto shortParts = estimatePartials (t - shortWindow);
        const auto shortFit = combinePartials (shortParts, known != knownB.end() ? known->second : 0.0, known != knownB.end());
        if (shortFit.hz <= 0.0)
            return;

        // The coarse note disagrees, other than by a harmonic step (see followNote()): the
        // partials have locked onto the wrong thing
        const bool tracking = tracker.voiced() && tracker.hz() > 0.0;
        const double disagreement = tracking ? centsBetween (shortFit.hz, tracker.hz()) : 0.0;
        if (tracking && std::abs (disagreement) > 30.0
            && ! (segmentAge() > 0.15 && isHarmonicStep (disagreement)))
        {
            if (++disagreeFrames >= 3)
            {
                startSegment (tracker.hz());
                disagreeFrames = 0;
                return;
            }
        }
        else
        {
            disagreeFrames = 0;
        }

        shortHz = shortFit.hz;
        shortSigma = shortFit.sigma;
        hasShort = true;

        // How fast it's gliding, in cents per 100 ms, over the last 100 ms
        glide.push_back ({ t, centsBetween (shortHz, segmentHz), 1.0 });
        while (! glide.empty() && glide.front().t < t - 0.1)
            glide.erase (glide.begin());
        double rateCents = 0.0;
        if (glide.size() >= 6)
        {
            const auto fit = fitPhase (glide, 0, (int) glide.size(), 1000.0);
            rateCents = fit.ok ? fit.slope * 0.1 : 0.0;
        }

        // Steady once the glide has stayed slow for 50 ms; settling again if it moves on
        const bool slow = glide.size() >= 6 && std::abs (rateCents) < 2.0;
        const bool fast = std::abs (rateCents) > 6.0;
        if (! steady)
        {
            steadyFor = slow ? steadyFor + hopSeconds : 0.0;
            if (steadyFor >= 0.05)
            {
                steady = true;
                steadyStart = t - 0.05;
            }
        }
        else if (fast)
        {
            steady = false;
            steadyFor = 0.0;
            hasLong = false;
        }

        if (steady)
        {
            const auto parts = estimatePartials (std::max (steadyStart, t - longWindow));
            const auto fit = combinePartials (parts, known != knownB.end() ? known->second : 0.0, known != knownB.end());
            if (fit.hz > 0.0)
            {
                longHz = fit.hz;
                longSigma = fit.sigma;
                hasLong = true;
                inharmonicity = fit.inharmonicity;
                inharmonicityMeasured = fit.fitted;

                if (fit.fitted && fit.inharmonicitySigma < 5.0e-5 && t - steadyStart > 0.2)
                {
                    auto& remembered = knownB[note];
                    remembered = known == knownB.end() ? fit.inharmonicity : 0.7 * remembered + 0.3 * fit.inharmonicity;
                }
            }
        }
        else
        {
            inharmonicity = shortFit.inharmonicity;
            inharmonicityMeasured = shortFit.fitted;
        }

        // Keep the rotator near the partials, so they stay in the filters' passband
        const double offset = std::abs (shortHz - referenceHz) * (double) partials.size();
        if (offset > 0.2 * bandwidth)
        {
            referenceHz = shortHz;
            rotatorStep = 2.0 * pi * referenceHz / analysisRate;
        }
    }

    //==========================================================================
    void chooseTarget (double hz)
    {
        if (! targets.strings.empty())
        {
            const int count = (int) targets.strings.size();
            if (targets.pinnedString >= 0 && targets.pinnedString < count)
            {
                currentString = targets.pinnedString;
            }
            else
            {
                int nearest = 0;
                double nearestCents = 1.0e9;
                for (int i = 0; i < count; ++i)
                {
                    const double c = std::abs (centsBetween (hz, targets.stringHz (i)));
                    if (c < nearestCents) { nearestCents = c; nearest = i; }
                }
                if (currentString < 0 || currentString >= count
                    || nearestCents + 20.0 < std::abs (centsBetween (hz, targets.stringHz (currentString))))
                    currentString = nearest;
            }
            currentNote = targets.strings[(size_t) currentString].midi;
            reading.string = currentString;
            reading.note = currentNote;
            reading.targetHz = targets.stringHz (currentString);
            return;
        }

        // Chromatic: the nearest note, moving on only past 60 cents
        const int nearest = (int) std::lround (hzToMidi (hz, targets.a4));
        int best = nearest;
        double bestCents = 1.0e9;
        for (int m = nearest - 1; m <= nearest + 1; ++m)
        {
            const double c = std::abs (centsBetween (hz, targets.noteHz (m)));
            if (c < bestCents) { bestCents = c; best = m; }
        }
        if (currentNote < 0 || std::abs (centsBetween (hz, targets.noteHz (currentNote))) > 60.0)
            currentNote = best;

        reading.string = -1;
        reading.note = currentNote;
        reading.targetHz = targets.noteHz (currentNote);
    }

    void updateReading()
    {
        updatePartialReading();

        if (segmentActive && hasShort)
        {
            const bool useLong = steady && hasLong;
            reading.state = useLong ? Reading::State::steady : Reading::State::settling;
            reading.hz = useLong ? longHz : shortHz;
            const double sigma = useLong ? longSigma : shortSigma;
            reading.sigmaCents = 1200.0 / std::log (2.0) * sigma / reading.hz;
            reading.inharmonicity = inharmonicity;
            reading.inharmonicityMeasured = inharmonicityMeasured;
            reading.heldSeconds = 0.0;
            chooseTarget (reading.hz);
            reading.cents = centsBetween (reading.hz, reading.targetHz);

            if (! steady && std::abs (reading.cents) > std::abs (peakCents))
                peakCents = reading.cents;
            reading.peakCents = peakCents;

            updateStrobe();
            return;
        }

        // Just started: the coarse note, until the partials have settled
        if (segmentActive)
        {
            reading.state = Reading::State::settling;
            reading.hz = tracker.voiced() ? tracker.hz() : referenceHz;
            reading.sigmaCents = 10.0;
            reading.heldSeconds = 0.0;
            reading.inharmonicityMeasured = false;
            chooseTarget (reading.hz);
            reading.cents = centsBetween (reading.hz, reading.targetHz);
            reading.peakCents = 0.0;
            reading.fundamentalLevel = 0.0f;
            return;
        }

        if (reading.state == Reading::State::held)
        {
            reading.heldSeconds = now() - heldSince;
            if (reading.heldSeconds > holdSeconds)
            {
                const auto level = reading.levelDb;
                const auto time = reading.time;
                reading = {};
                reading.levelDb = level;
                reading.time = time;
            }
            return;
        }

        if (! segmentActive && reading.state != Reading::State::none)
            reading.state = Reading::State::none;
    }

    /** The strobe, turned by the cents as measured, the needle's own, a step each hop: always the
        way the needle leans, and as steady. The first partial's raw phase, scaled up to turn as fast
        for a cent on every note, quivered with its noise, and near the note could turn against
        the needle, as it follows the last few milliseconds where the reading averages longer. */
    void updateStrobe()
    {
        const double turns = reading.strobeTurns + strobeTurnsPerSecondPerCent * reading.cents * hopSeconds;
        reading.strobeTurns = turns - std::floor (turns);

        double strongest = 0.0;
        for (const auto& p : partials)
            strongest = std::max (strongest, p.magnitude);
        reading.fundamentalLevel = partials.empty() || strongest <= 0.0 ? 0.0f
                                 : (float) std::min (1.0, partials.front().magnitude / strongest);
    }

    //==========================================================================
    double rate = 48000.0, analysisRate = 16000.0;
    int factor = 1, phaseInFactor = 0, hop = 80, sinceHop = 0, pointInterval = 40, sincePoint = 0;
    std::vector<Biquad> antiAlias;
    Biquad highPass;

    std::vector<double> history, frame;
    int historySize = 1;
    long long written = 0;

    std::array<Yin, 3> yins;   // Short, medium and long windows
    std::vector<Candidate> candidates;
    NoteTracker tracker;

    double floorDb = 0.0;
    std::array<double, 32> levels {};
    int levelIndex = 0;
    double sinceOnset = 1.0e9;

    // The note being followed
    bool segmentActive = false;
    double segmentStart = 0.0, segmentHz = 0.0, referenceHz = 0.0, lastNoteHz = 0.0;
    int unvoicedFrames = 0, awayFrames = 0, disagreeFrames = 0;
    std::vector<Partial> partials;
    double bandwidth = 25.0, settleTime = 0.06, filterDelay = 0.0;
    double rotatorPhase = 0.0, rotatorStep = 0.0;
    std::vector<double> rotatorHistory;
    size_t rotatorWrite = 0;

    bool hasShort = false, hasLong = false, steady = false, inharmonicityMeasured = false;
    double shortHz = 0.0, shortSigma = 0.0, longHz = 0.0, longSigma = 0.0, inharmonicity = 0.0;
    double steadyFor = 0.0, steadyStart = 0.0, peakCents = 0.0, heldSince = 0.0;
    std::vector<PhasePoint> glide;
    std::map<int, double> knownB;

    Targets targets;
    int currentNote = -1, currentString = -1;
    Reading reading;

};

} // namespace TunerDsp
