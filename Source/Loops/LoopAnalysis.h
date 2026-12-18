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
#include <cstddef>
#include <vector>

/**
    The Loop Player's own detection, for loops whose names, chunks and a DAW's analysis don't say:
    tempo (from the length, as whole bars, checked against the onsets), key (pitched loops), the
    kick's note (drum loops), drums or pitched, and two measures of feel (swing, hits a beat).

    All of it works on one channel (a mix of the loop's) at its own rate, and is quick: a loop of a
    few seconds takes milliseconds. Run on a worker, in the background, never on the audio thread.
*/
namespace LoopAnalysis
{
constexpr double lowestTempo = 60.0, highestTempo = 200.0;

/** The channels mixed to one. */
inline std::vector<float> mixToMono (const std::vector<std::vector<float>>& channels)
{
    std::vector<float> mono (channels.empty() ? 0 : channels.front().size(), 0.0f);
    const float share = channels.empty() ? 0.0f : 1.0f / (float) channels.size();

    for (const auto& c : channels)
        for (size_t i = 0; i < mono.size() && i < c.size(); ++i)
            mono[i] += c[i] * share;

    return mono;
}

//==============================================================================
/** How strongly each frame starts something: the rise in energy (dB) over the frame before, in the
    whole band and the high band, the larger. A frame is `hop` samples. */
inline std::vector<double> onsetStrength (const std::vector<float>& x, size_t hop)
{
    const auto frames = hop > 0 ? x.size() / hop : 0;
    std::vector<double> full (frames), high (frames), strength (frames, 0.0);

    for (size_t f = 0; f < frames; ++f)
    {
        double a = 0, b = 0;

        for (size_t i = f * hop; i < (f + 1) * hop; ++i)
        {
            a += (double) x[i] * x[i];
            const double d = i > 0 ? (double) x[i] - x[i - 1] : 0.0;
            b += d * d;
        }

        full[f] = 10.0 * std::log10 (a / (double) hop + 1.0e-10);
        high[f] = 10.0 * std::log10 (b / (double) hop + 1.0e-10);
    }

    for (size_t f = 1; f < frames; ++f)
        strength[f] = std::max (0.0, std::max (full[f] - full[f - 1], high[f] - high[f - 1]));

    return strength;
}

/** A correlation of a loop's onset strength with itself shifted round by `lag` frames (as a loop
    goes round), from 0 to 1, with a fraction of a frame read between frames. */
inline double circularCorrelation (const std::vector<double>& s, double lag)
{
    const auto n = s.size();

    if (n < 4)
        return 0;

    double mean = 0;
    for (auto v : s)
        mean += v;
    mean /= (double) n;

    double energy = 0, sum = 0;
    const auto whole = (size_t) std::floor (lag);
    const auto frac = lag - (double) whole;

    for (size_t i = 0; i < n; ++i)
    {
        const double a = s[i] - mean;
        const double b0 = s[(i + whole) % n] - mean, b1 = s[(i + whole + 1) % n] - mean;
        sum += a * (b0 * (1.0 - frac) + b1 * frac);
        energy += a * a;
    }

    return energy > 0 ? std::max (0.0, sum / energy) : 0.0;
}

struct TempoEstimate
{
    double bpm = 0;             // 0: none believable
    double score = 0;           // how well its beats repeat in the onsets, 0 to 1
    double margin = 0;          // over the next best
};

/** The tempo its onsets support best, from 60 to 200 BPM: its beat, two beats and half a beat
    repeat in the onset strength (as a loop goes round), with a mild leaning towards 115 BPM to settle
    half or double. Then made a whole number of beats of the loop's length, if that's within 3%
    (a loop with a short tail or trimmed a little keeps the tempo found). */
inline TempoEstimate estimateTempo (const std::vector<float>& mono, double rate, int beatsPerBar = 4)
{
    TempoEstimate best;
    const auto seconds = rate > 0 ? (double) mono.size() / rate : 0.0;

    if (seconds < 0.5)
        return best;

    beatsPerBar = beatsPerBar > 0 ? beatsPerBar : 4;
    const auto hop = std::max<size_t> (32, (size_t) std::lround (rate * 0.005));
    const auto strength = onsetStrength (mono, hop);
    const double framesPerSecond = rate / (double) hop;
    double second = 0;

    for (double bpm = lowestTempo; bpm <= highestTempo; bpm += 0.25)
    {
        const double beatFrames = 60.0 / bpm * framesPerSecond;

        // Two beats or more must fit in the loop to be seen to repeat
        if (2.0 * 60.0 / bpm > seconds)
            continue;

        const double score = 0.45 * circularCorrelation (strength, beatFrames) + 0.35 * circularCorrelation (strength, 2.0 * beatFrames)
                           + 0.2 * circularCorrelation (strength, beatFrames * 0.5);
        const double leaning = std::exp (-0.5 * std::pow (std::log2 (bpm / 115.0) / 0.5, 2.0));
        const double total = score * (0.6 + 0.4 * leaning);

        if (total > best.score)
        {
            // The runner-up is a different tempo, not this one's neighbor
            if (std::abs (bpm - best.bpm) > 3.0)
                second = best.score;

            best.bpm = bpm;
            best.score = total;
        }
        else if (total > second && std::abs (bpm - best.bpm) > 3.0)
        {
            second = total;
        }
    }

    best.margin = best.score - second;

    // Nothing repeats: no tempo is better than a guess
    if (best.score < 0.08)
        return {};

    // Whole beats of the length, preferring whole bars
    const double beats = seconds * best.bpm / 60.0;

    for (const double unit : { (double) beatsPerBar, 1.0 })
    {
        const double whole = std::round (beats / unit) * unit;

        const double snapped = whole * 60.0 / seconds;

        if (whole >= 1 && std::abs (snapped / best.bpm - 1.0) <= 0.03 && snapped >= lowestTempo && snapped <= highestTempo)
        {
            best.bpm = snapped;
            break;
        }
    }

    return best;
}

/** A tempo from elsewhere (the system's analysis) checked against the length: kept if it makes the
    loop a whole number of bars (to a third of a beat), or if half or double it does; 0 if not. */
inline double barCheckedTempo (double bpm, double seconds, int beatsPerBar = 4)
{
    if (bpm <= 0 || seconds <= 0)
        return 0;

    beatsPerBar = beatsPerBar > 0 ? beatsPerBar : 4;

    for (const double factor : { 1.0, 0.5, 2.0 })
    {
        const double t = bpm * factor;

        if (t < 50.0 || t > 210.0)
            continue;

        const double beats = seconds * t / 60.0;
        const double bars = std::round (beats / beatsPerBar);

        if (bars >= 1 && std::abs (beats - bars * beatsPerBar) <= 1.0 / 3.0)
            return bars * beatsPerBar * 60.0 / seconds;   // exactly whole bars
    }

    return 0;
}

//==============================================================================
namespace Detail
{
    /** The power of a frequency in part of a signal, Hann-windowed (a Goertzel filter). */
    inline double powerAt (const std::vector<float>& x, size_t start, size_t count, double hz, double rate)
    {
        const double w = 2.0 * M_PI * hz / rate;
        const double c = 2.0 * std::cos (w);
        double s1 = 0, s2 = 0;
        const auto end = std::min (x.size(), start + count);

        for (size_t i = start; i < end; ++i)
        {
            const double window = 0.5 - 0.5 * std::cos (2.0 * M_PI * (double) (i - start) / (double) std::max<size_t> (1, count - 1));
            const double s = (double) x[i] * window + c * s1 - s2;
            s2 = s1;
            s1 = s;
        }

        return s1 * s1 + s2 * s2 - c * s1 * s2;
    }

    /** Every `factor`th sample, after a simple average of that many, for slower analyses. */
    inline std::vector<float> decimate (const std::vector<float>& x, size_t factor)
    {
        if (factor <= 1)
            return x;

        std::vector<float> out (x.size() / factor);

        for (size_t i = 0; i < out.size(); ++i)
        {
            float sum = 0;
            for (size_t j = 0; j < factor; ++j)
                sum += x[i * factor + j];
            out[i] = sum / (float) factor;
        }

        return out;
    }

    inline double noteHz (double midi)      { return 440.0 * std::pow (2.0, (midi - 69.0) / 12.0); }

    /** The energy of part of a signal below about `hz` (two one-pole low-passes), and of all of it. */
    inline void lowAndAll (const std::vector<float>& x, size_t start, size_t count, double hz, double rate, double& low, double& all)
    {
        const double a = std::exp (-2.0 * M_PI * hz / rate);
        double y1 = 0, y2 = 0;
        low = all = 0;
        const auto end = std::min (x.size(), start + count);

        for (size_t i = start; i < end; ++i)
        {
            y1 = (1.0 - a) * x[i] + a * y1;
            y2 = (1.0 - a) * y1 + a * y2;
            low += y2 * y2;
            all += (double) x[i] * x[i];
        }
    }
} // namespace Detail

struct KeyEstimate
{
    int root = -1;              // 0 is C; -1 none
    bool minor = false;
    double confidence = 0;      // the best key's correlation less the next's
};

/** The key, from how much of each pitch class sounds (notes from C2 to B5, in frames), matched
    against major and minor key profiles. None if nothing tonal sounds. */
inline KeyEstimate estimateKey (const std::vector<float>& mono, double rate)
{
    KeyEstimate result;
    const auto factor = std::max<size_t> (1, (size_t) (rate / 11025.0));
    const auto x = Detail::decimate (mono, factor);
    const auto r = rate / (double) factor;
    const auto frame = (size_t) 4096;

    if (x.size() < frame)
        return result;

    double chroma[12] {};

    for (size_t start = 0; start + frame <= x.size(); start += frame / 2)
        for (int note = 36; note < 84; ++note)
            chroma[note % 12] += Detail::powerAt (x, start, frame, Detail::noteHz (note), r);

    double total = 0, peak = 0;
    for (auto c : chroma)
    {
        total += c;
        peak = std::max (peak, c);
    }

    if (total <= 1.0e-9 || peak < 1.6 * total / 12.0)
        return result;   // flat: noise or drums

    static const double major[12] { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double minor[12] { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

    auto correlate = [&chroma] (const double* profile, int root)
    {
        double mx = 0, my = 0;
        for (int i = 0; i < 12; ++i)
        {
            mx += chroma[(i + root) % 12];
            my += profile[i];
        }
        mx /= 12;
        my /= 12;

        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i)
        {
            const double a = chroma[(i + root) % 12] - mx, b = profile[i] - my;
            sxy += a * b;
            sxx += a * a;
            syy += b * b;
        }

        return sxx > 0 && syy > 0 ? sxy / std::sqrt (sxx * syy) : 0.0;
    };

    double best = -2, next = -2;

    for (int root = 0; root < 12; ++root)
    {
        for (int m = 0; m < 2; ++m)
        {
            const double c = correlate (m == 0 ? major : minor, root);

            if (c > best)
            {
                next = best;
                best = c;
                result.root = root;
                result.minor = m == 1;
            }
            else if (c > next)
            {
                next = c;
            }
        }
    }

    result.confidence = best - next;

    if (best < 0.5)
        result = {};

    return result;
}

//==============================================================================
/** The kick's note (MIDI, with a fraction for cents) in a drum loop: at the hits with the most low
    end, the strongest frequency from 30 to 150 Hz, from 20 to 250 ms after the hit, where its
    pitch has settled; the median over them. 0 if there's no kick to speak of. */
inline double estimateKickNote (const std::vector<float>& mono, double rate, const std::vector<size_t>& onsets)
{
    if (onsets.empty() || rate <= 0)
        return 0;

    const auto factor = std::max<size_t> (1, (size_t) (rate / 2000.0));
    const auto x = Detail::decimate (mono, factor);
    const auto r = rate / (double) factor;
    const auto from = (size_t) (0.02 * r), count = (size_t) (0.23 * r);

    struct Hit { double low = 0; double note = 0; };
    std::vector<Hit> hits;
    double lowTotal = 0, total = 0;

    for (auto o : onsets)
    {
        const auto start = o / factor + from;

        if (start + count > x.size())
            continue;

        Hit hit;
        double bestPower = 0, all = 0;
        Detail::lowAndAll (x, start, count, 150.0, r, hit.low, all);
        lowTotal += hit.low;
        total += all;

        // A quarter-semitone scan, then a finer one about the best
        for (double note = 23.0; note <= 51.0; note += 0.25)
        {
            const auto p = Detail::powerAt (x, start, count, Detail::noteHz (note), r);

            if (p > bestPower)
            {
                bestPower = p;
                hit.note = note;
            }
        }

        for (double note = hit.note - 0.25; note <= hit.note + 0.25; note += 0.05)
        {
            const auto p = Detail::powerAt (x, start, count, Detail::noteHz (note), r);

            if (p > bestPower)
            {
                bestPower = p;
                hit.note = note;
            }
        }

        hits.push_back (hit);
    }

    if (hits.empty())
        return 0;

    double loudest = 0;
    for (const auto& h : hits)
        loudest = std::max (loudest, h.low);

    // Too little low end after the hits: no kick
    if (loudest <= 0 || lowTotal < 0.15 * total)
        return 0;

    std::vector<double> notes;
    for (const auto& h : hits)
        if (h.low >= 0.5 * loudest)
            notes.push_back (h.note);

    std::nth_element (notes.begin(), notes.begin() + (long) (notes.size() / 2), notes.end());
    return notes[notes.size() / 2];
}

//==============================================================================
/** What a loop is, as far as the audio says. */
enum class Content { unknown, drums, drumsNoLowEnd, pitched };

/** Drums (with or without a kick's low end) or pitched, from how its hits decay (`sustainDb`, see
    LoopRender::measureSlices), how many it has a beat, and whether a key stands out. */
inline Content classify (const std::vector<float>& mono, double rate, double hitsPerBeat, double sustainDb, const KeyEstimate& key)
{
    if (mono.empty() || rate <= 0)
        return Content::unknown;

    const bool percussive = hitsPerBeat >= 1.0 && sustainDb <= -9.0;

    if (! percussive)
        return key.root >= 0 && (key.confidence >= 0.1 || sustainDb > -6.0) ? Content::pitched : Content::unknown;

    if (key.root >= 0 && key.confidence > 0.15 && sustainDb > -12.0)
        return Content::pitched;   // plucked or played, with clear notes

    // The low end's share: below about 150 Hz, against the whole
    double low = 0, all = 0;
    Detail::lowAndAll (mono, 0, mono.size(), 150.0, rate, low, all);
    return all > 0 && low / all > 0.08 ? Content::drums : Content::drumsNoLowEnd;
}

struct Feel
{
    double swing = -1;          // off-beat eighths' place in the beat: 0.5 straight, 0.67 triplet; -1 unknown
    double hitsPerBeat = 0;
};

/** Swing, from where the hits between beats fall; and how busy it is. */
inline Feel measureFeel (const std::vector<size_t>& onsets, double rate, double bpm, double seconds)
{
    Feel feel;

    if (bpm <= 0 || rate <= 0 || seconds <= 0)
        return feel;

    const double beat = 60.0 / bpm * rate;
    feel.hitsPerBeat = (double) onsets.size() / (seconds * bpm / 60.0);

    double sum = 0;
    int count = 0;

    for (auto o : onsets)
    {
        // Hits are placed a little before their attack: a couple of ms back in
        const double place = std::fmod ((double) o + 0.0015 * rate, beat) / beat;

        if (place > 0.4 && place < 0.8)
        {
            sum += place;
            ++count;
        }
    }

    if (count >= 2)
        feel.swing = sum / count;

    return feel;
}
} // namespace LoopAnalysis
