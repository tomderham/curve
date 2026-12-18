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

   Uses Signalsmith Stretch, Copyright (c) 2022 Geraint Luff / Signalsmith
   Audio Ltd., and Signalsmith Linear, Copyright (c) 2025 Signalsmith Audio,
   both MIT: see third_party/signalsmith-stretch/LICENSE.txt and
   third_party/signalsmith-stretch/signalsmith-linear/LICENSE.txt.
==============================================================================
*/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#if defined(__clang__)
 #pragma clang diagnostic push
 #pragma clang diagnostic ignored "-Wshadow"
 #pragma clang diagnostic ignored "-Wsign-conversion"
 #pragma clang diagnostic ignored "-Wconversion"
 #pragma clang diagnostic ignored "-Wfloat-conversion"
 #pragma clang diagnostic ignored "-Wimplicit-float-conversion"
 #pragma clang diagnostic ignored "-Wshorten-64-to-32"
 #pragma clang diagnostic ignored "-Wunused-parameter"
 #pragma clang diagnostic ignored "-Wextra-semi"
 #pragma clang diagnostic ignored "-Wdeprecated-copy"
 #pragma clang diagnostic ignored "-Wdeprecated-copy-with-user-provided-copy"
 #pragma clang diagnostic ignored "-Wfloat-equal"
#endif
#include "../../third_party/signalsmith-stretch/signalsmith-stretch.h"
#if defined(__clang__)
 #pragma clang diagnostic pop
#endif

/**
    The Loop Player's renderers: one cycle of a loop, made to last a given number of beats at a new
    tempo, ahead of time (on a worker, never in the audio callback).

    - Slices, for drums: the loop is split at its onsets, and each slice is placed at its new time on
      the grid, its sound unchanged, so transients stay intact at any tempo. A slice made longer than
      its gap is faded out at the next slice's start; the gap a shorter one leaves is filled with a
      short crossfaded repeat of its end (a tail extension) when it's long enough to hear.
    - Stretch, for pitched loops and drums that slice badly: Signalsmith Stretch, run over the loop
      with a wrap of it each side, so the cycle it gives joins up end to start.

    Audio is planar: a vector of samples per channel, all at one sample rate.
*/
namespace LoopRender
{
using Channels = std::vector<std::vector<float>>;

inline size_t lengthOf (const Channels& audio)  { return audio.empty() ? 0 : audio.front().size(); }

//==============================================================================
/** A loop's cycle in beats: its length at its tempo, to whole bars when it's within a third of a
    beat of them (a loop trimmed a little short, or with a short tail), otherwise to whole beats (a
    loop of a bar and a half stays one), at least one. 0 with no tempo. */
inline double cycleBeats (double seconds, double bpm, int beatsPerBar = 4)
{
    if (seconds <= 0 || bpm <= 0)
        return 0;

    beatsPerBar = beatsPerBar > 0 ? beatsPerBar : 4;
    const double beats = seconds * bpm / 60.0;
    const double bars = std::round (beats / beatsPerBar);

    if (bars >= 1 && std::abs (beats - bars * beatsPerBar) <= 1.0 / 3.0)
        return bars * beatsPerBar;

    return std::max (1.0, std::round (beats));
}

//==============================================================================
struct OnsetOptions
{
    double hopSeconds = 0.005;          // the detection's frame step
    double riseDb = 5.0;                // a frame's rise over the two before it that counts as a hit
    double floorDb = -45.0;             // below the loop's loudest frame by this, nothing counts
    double minimumGapSeconds = 0.045;   // hits closer together are one
    double preRollSeconds = 0.0015;     // a slice starts this much before its hit's attack
};

/** The sample positions of a loop's hits (drum onsets), from a frame-energy rise in the whole band
    and in its high band (the click of a kick or a hat). Each is moved back to just before its
    attack, so a slice starting there keeps its transient. Sorted; the first may be 0. */
inline std::vector<size_t> detectOnsets (const Channels& audio, double rate, const OnsetOptions& options = {})
{
    std::vector<size_t> onsets;
    const auto length = lengthOf (audio);

    if (length == 0 || rate <= 0)
        return onsets;

    // Mono, and a high band (the first difference) of it
    std::vector<float> mono (length, 0.0f), high (length, 0.0f);
    const float share = 1.0f / (float) audio.size();

    for (const auto& channel : audio)
        for (size_t i = 0; i < length; ++i)
            mono[i] += channel[i] * share;

    for (size_t i = 1; i < length; ++i)
        high[i] = mono[i] - mono[i - 1];

    const auto hop = std::max<size_t> (16, (size_t) std::lround (options.hopSeconds * rate));
    const auto frames = (length + hop - 1) / hop;

    if (frames < 3)
        return onsets;

    // Energy in dB of each frame, two hops long, in both bands
    auto energies = [&] (const std::vector<float>& x)
    {
        std::vector<double> db (frames);

        for (size_t f = 0; f < frames; ++f)
        {
            double sum = 0;
            const auto start = f * hop;
            const auto end = std::min (length, start + 2 * hop);

            for (size_t i = start; i < end; ++i)
                sum += (double) x[i] * x[i];

            db[f] = 10.0 * std::log10 (sum / (double) std::max<size_t> (1, end - start) + 1.0e-12);
        }

        return db;
    };

    const auto full = energies (mono), hf = energies (high);
    const auto loudest = *std::max_element (full.begin(), full.end());
    const auto loudestHigh = *std::max_element (hf.begin(), hf.end());

    // How much each frame rises over the louder of the two before it, in either band
    std::vector<double> rise (frames, 0.0);

    for (size_t f = 0; f < frames; ++f)
    {
        auto riseIn = [f] (const std::vector<double>& db, double top, double floorDb)
        {
            if (db[f] < top + floorDb)
                return 0.0;

            const double before = f == 0 ? -120.0 : std::max (db[f - 1], f >= 2 ? db[f - 2] : -120.0);
            return std::max (0.0, db[f] - before);
        };

        rise[f] = std::max (riseIn (full, loudest, options.floorDb), riseIn (hf, loudestHigh, options.floorDb));
    }

    const auto minimumGap = (size_t) std::lround (options.minimumGapSeconds * rate);
    const auto preRoll = (size_t) std::lround (options.preRollSeconds * rate);
    size_t lastFrame = 0;
    bool any = false;

    for (size_t f = 0; f < frames; ++f)
    {
        // A peak of the rise, over the threshold
        if (rise[f] < options.riseDb || (f > 0 && rise[f - 1] > rise[f]) || (f + 1 < frames && rise[f + 1] > rise[f]))
            continue;

        // The attack: in the frame before and this one, the first sample over a quarter of their peak
        const auto searchStart = f == 0 ? (size_t) 0 : (f - 1) * hop;
        const auto searchEnd = std::min (length, (f + 2) * hop);
        float peak = 0;

        for (size_t i = searchStart; i < searchEnd; ++i)
            peak = std::max (peak, std::abs (mono[i]));

        size_t attack = searchStart;

        for (size_t i = searchStart; i < searchEnd; ++i)
        {
            if (std::abs (mono[i]) >= 0.25f * peak)
            {
                attack = i;
                break;
            }
        }

        const auto position = attack > preRoll ? attack - preRoll : 0;

        if (any && (f - lastFrame) * hop < minimumGap)
        {
            // Two peaks of one hit: the bigger rise stands
            if (rise[f] > rise[lastFrame])
            {
                onsets.back() = std::max (position, onsets.size() >= 2 ? onsets[onsets.size() - 2] + 1 : (size_t) 0);
                lastFrame = f;
            }

            continue;
        }

        if (! onsets.empty() && position <= onsets.back())
            continue;

        onsets.push_back (position);
        lastFrame = f;
        any = true;
    }

    return onsets;
}

//==============================================================================
/** The renderer to use for a loop. */
enum class Method { slices, stretch };

/** How a loop's slices behave, for choosing between the renderers. */
struct SliceStats
{
    double hitsPerBeat = 0;     // onsets in the cycle per beat
    double sustainDb = 0;       // the median slice's last quarter, below its loudest part
};

inline SliceStats measureSlices (const Channels& audio, const std::vector<size_t>& onsets, double beats)
{
    SliceStats stats;
    const auto length = lengthOf (audio);

    if (length == 0 || beats <= 0)
        return stats;

    stats.hitsPerBeat = (double) onsets.size() / beats;

    std::vector<double> sustains;

    for (size_t s = 0; s < onsets.size(); ++s)
    {
        const auto start = onsets[s];
        const auto end = s + 1 < onsets.size() ? onsets[s + 1] : length;

        if (end <= start + 64)
            continue;

        double loudest = 0, last = 0;

        // Loudness in eight parts; the slice's tail is its last two
        for (int part = 0; part < 8; ++part)
        {
            const auto a = start + (end - start) * (size_t) part / 8;
            const auto b = start + (end - start) * (size_t) (part + 1) / 8;
            double sum = 0;

            for (const auto& channel : audio)
                for (size_t i = a; i < b; ++i)
                    sum += (double) channel[i] * channel[i];

            const auto mean = sum / (double) std::max<size_t> (1, (b - a) * audio.size());
            loudest = std::max (loudest, mean);

            if (part >= 6)
                last += mean * 0.5;
        }

        if (loudest > 0)
            sustains.push_back (10.0 * std::log10 (std::max (last, 1.0e-12) / loudest));
    }

    if (! sustains.empty())
    {
        std::nth_element (sustains.begin(), sustains.begin() + (std::ptrdiff_t) (sustains.size() / 2), sustains.end());
        stats.sustainDb = sustains[sustains.size() / 2];
    }

    return stats;
}

/** Pitched loops stretch. Drums slice, unless too few hits were found to place (a swell, a wash of
    cymbal, or hits too even to tell apart). Anything else slices only if it has the hits and decays
    as drums do. */
inline Method chooseMethod (bool pitched, bool drums, const SliceStats& stats)
{
    if (pitched)
        return Method::stretch;

    if (drums)
        return stats.hitsPerBeat >= 0.75 ? Method::slices : Method::stretch;

    return stats.hitsPerBeat >= 1.0 && stats.sustainDb <= -9.0 ? Method::slices : Method::stretch;
}

//==============================================================================
struct SliceOptions
{
    double fadeSeconds = 0.003;         // a slice cut short fades out over this, past the next start
    double fadeInSeconds = 0.0005;      // a slice that doesn't follow on from the one before fades in
    double minimumGapSeconds = 0.008;   // a gap under this is left, not extended
    double tailSeconds = 0.04;          // the longest part of a slice's end that's repeated into a gap
    double preRollSeconds = 0.0015;     // how far each slice starts before its hit (as OnsetOptions):
                                        // the hit, not the slice's start, goes on its new time
};

namespace Detail
{
    /** A part of a channel read at `ratio` times its speed (cubic interpolation): `ratio` above 1 is
        higher and shorter. */
    inline std::vector<float> resample (const std::vector<float>& x, size_t start, size_t end, double ratio)
    {
        const auto count = end > start ? (size_t) std::floor ((double) (end - start - 1) / ratio) + 1 : (size_t) 0;
        std::vector<float> out (count);

        auto at = [&x, start, end] (long i)
        {
            const auto j = (long) start + i;
            return j < (long) start || j >= (long) end ? 0.0f : x[(size_t) j];
        };

        for (size_t n = 0; n < count; ++n)
        {
            const double position = (double) n * ratio;
            const auto i = (long) position;
            const auto t = (float) (position - (double) i);
            const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);

            // Catmull-Rom
            out[n] = y1 + 0.5f * t * (y2 - y0 + t * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3 + t * (3.0f * (y1 - y2) + y3 - y0)));
        }

        return out;
    }
} // namespace Detail

/** One cycle of a loop at a new tempo, by slices.

    `source` is the loop; its cycle is its first `sourceCycle` samples (which may be a little more or
    less than its length: a trimmed loop, or one with a tail). The result is `outputLength` samples, the
    cycle at the new tempo, to be played round and round: a slice ringing past the end wraps to the
    start. `onsets` are the slices' starts in the source (see detectOnsets()).

    `pitchRatio` retunes the drums: each slice is played faster or slower (varispeed), which also
    makes it shorter or longer, so cut slices and filled gaps work as for a tempo change. */
inline Channels renderSlices (const Channels& source, double sourceCycle, const std::vector<size_t>& onsets,
                              size_t outputLength, double rate, const SliceOptions& options = {}, double pitchRatio = 1.0)
{
    const auto channels = source.size();
    const auto length = lengthOf (source);
    Channels out (channels, std::vector<float> (outputLength, 0.0f));

    if (length == 0 || outputLength == 0 || sourceCycle <= 0)
        return out;

    const double scale = (double) outputLength / sourceCycle;

    // The slices' starts in the cycle, from 0
    std::vector<size_t> starts { 0 };

    for (auto o : onsets)
        if (o > starts.back() && (double) o < sourceCycle - 1.0 && o < length)
            starts.push_back (o);

    const auto fade = std::max<size_t> (1, (size_t) std::lround (options.fadeSeconds * rate));
    const auto fadeIn = std::max<size_t> (1, (size_t) std::lround (options.fadeInSeconds * rate));
    const auto minimumGap = (size_t) std::lround (options.minimumGapSeconds * rate);
    const auto longestTail = std::max<size_t> (8, (size_t) std::lround (options.tailSeconds * rate));
    const auto preRoll = (double) std::lround (options.preRollSeconds * rate);

    const bool retuned = pitchRatio > 0.0 && std::abs (pitchRatio - 1.0) > 1.0e-9;
    const double ratio = retuned ? pitchRatio : 1.0;

    // Where a slice starts in the result: its hit (its pre-roll into it, retuned) at the hit's new time
    auto placed = [&] (size_t sourceStart)
    {
        if (sourceStart == 0)
            return (size_t) 0;

        return (size_t) std::max (0.0, (double) std::llround (((double) sourceStart + preRoll) * scale) - std::round (preRoll / ratio));
    };

    Channels retunedSlice (channels);

    auto add = [&] (size_t channel, size_t at, float value)
    {
        out[channel][at % outputLength] += value;
    };

    bool followsOn = true;  // the slice before ran right up to this one's start, as in the source

    for (size_t s = 0; s < starts.size(); ++s)
    {
        const auto sourceStart = starts[s];
        const bool last = s + 1 == starts.size();
        const auto outStart = placed (sourceStart);
        const auto outNext = last ? outputLength : std::min (outputLength, placed (starts[s + 1]));
        const auto gap = outNext > outStart ? outNext - outStart : 0;

        // What the slice has: up to the next slice's start, or for the last, to the end of the file;
        // retuned, read faster or slower
        const auto sourceEnd = last ? length : starts[s + 1];

        if (retuned)
            for (size_t c = 0; c < channels; ++c)
                retunedSlice[c] = Detail::resample (source[c], sourceStart, sourceEnd, ratio);

        const auto have = retuned ? retunedSlice[0].size() : sourceEnd - sourceStart;

        auto sliceData = [&] (size_t c) -> const float*
        {
            return retuned ? retunedSlice[c].data() : source[c].data() + sourceStart;
        };

        if (have == 0)
            continue;

        // Fades in if the slice before didn't run on into it, so it doesn't start with a step
        const auto inLength = followsOn ? (size_t) 0 : std::min (fadeIn, have);

        auto gainAt = [&] (size_t i)
        {
            return i < inLength ? (float) (i + 1) / (float) (inLength + 1) : 1.0f;
        };

        if (have >= gap)
        {
            // Longer than its gap (or just as long): cut at the next start, fading out past it
            const auto ring = std::min (have - gap, fade);

            for (size_t c = 0; c < channels; ++c)
            {
                const auto* in = sliceData (c);

                for (size_t i = 0; i < gap; ++i)
                    add (c, outStart + i, in[i] * gainAt (i));

                for (size_t i = 0; i < ring; ++i)
                    add (c, outStart + gap + i, in[gap + i] * gainAt (gap + i) * (1.0f - (float) (i + 1) / (float) (ring + 1)));
            }

            followsOn = ring == 0 && have == gap;
            continue;
        }

        // Shorter: the whole slice, then the gap left filled with repeats of its end, if it's long
        // enough to hear and the slice long enough to give one; otherwise the slice fades out
        const auto missing = gap - have;
        const auto tail = std::min (longestTail, have / 2);
        const bool extend = missing >= minimumGap && tail >= 32;

        if (! extend)
        {
            const auto out_ = std::min (fade, have);

            for (size_t c = 0; c < channels; ++c)
            {
                const auto* in = sliceData (c);

                for (size_t i = 0; i < have; ++i)
                {
                    const auto fromEnd = have - i;
                    const auto fadeOut = fromEnd <= out_ ? (float) fromEnd / (float) (out_ + 1) : 1.0f;
                    add (c, outStart + i, in[i] * gainAt (i) * fadeOut);
                }
            }

            followsOn = false;
            continue;
        }

        // The tail extension: the slice's last `tail` samples, again and again, each overlapping the
        // one before by a quarter of it, crossfaded with equal gain; faded out before the next start
        const auto overlap = std::max<size_t> (4, tail / 4);
        const auto step = tail - overlap;
        const auto total = gap;                         // the slice, then the extension
        const auto finalFade = std::min (fade, missing);

        for (size_t c = 0; c < channels; ++c)
        {
            const auto* in = sliceData (c);
            std::vector<float> slice (total, 0.0f);

            for (size_t i = 0; i < have; ++i)
                slice[i] = in[i] * gainAt (i);

            // Each repeat starts `overlap` before the end of what's there: it fades in as that fades out
            const auto* tailStart = in + (have - tail);

            for (size_t at = have - overlap; at < total; at += step)
            {
                for (size_t i = 0; i < tail && at + i < total; ++i)
                {
                    const float x = tailStart[i];

                    if (i < overlap)
                    {
                        const float up = (float) (i + 1) / (float) (overlap + 1);
                        slice[at + i] = slice[at + i] * (1.0f - up) + x * up;
                    }
                    else
                    {
                        slice[at + i] = x;
                    }
                }
            }

            for (size_t i = 0; i < total; ++i)
            {
                const auto fromEnd = total - i;
                const auto fadeOut = fromEnd <= finalFade ? (float) fromEnd / (float) (finalFade + 1) : 1.0f;
                add (c, outStart + i, slice[i] * fadeOut);
            }
        }

        followsOn = false;
    }

    return out;
}

//==============================================================================
/** One cycle of a loop at a new tempo, by Signalsmith Stretch. Its cycle (its first `sourceCycle`
    samples; a tail past it is folded onto its start, a short one padded with silence) is stretched
    with a wrap of up to a second of it each side, and the middle taken, crossfaded at its end into
    what comes before its start, so it loops without a seam. */
inline Channels renderStretch (const Channels& source, double sourceCycle, size_t outputLength, double rate,
                               double pitchRatio = 1.0)
{
    const bool retuned = pitchRatio > 0.0 && std::abs (pitchRatio - 1.0) > 1.0e-9;
    const auto channels = source.size();
    const auto length = lengthOf (source);
    Channels out (channels, std::vector<float> (outputLength, 0.0f));

    if (length == 0 || outputLength == 0 || sourceCycle < 1 || channels == 0)
        return out;

    // The cycle, with anything past it folded onto its start
    const auto cycle = (size_t) std::llround (sourceCycle);
    Channels loop (channels, std::vector<float> (cycle, 0.0f));

    for (size_t c = 0; c < channels; ++c)
        for (size_t i = 0; i < length; ++i)
            loop[c][i % cycle] += source[c][i];

    if (outputLength == cycle && ! retuned)
        return loop;

    const double scale = (double) outputLength / (double) cycle;
    const auto wrap = std::min (cycle, (size_t) std::lround (rate));
    const auto inLength = cycle + 2 * wrap;
    const auto outWrap = (size_t) std::llround ((double) wrap * scale);
    const auto outLength = outputLength + 2 * outWrap;

    Channels in (channels, std::vector<float> (inLength));
    Channels stretched (channels, std::vector<float> (outLength, 0.0f));

    for (size_t c = 0; c < channels; ++c)
        for (size_t i = 0; i < inLength; ++i)
            in[c][i] = loop[c][(i + cycle - wrap) % cycle];

    signalsmith::stretch::SignalsmithStretch<float> stretch;
    stretch.presetDefault ((int) channels, (float) rate);

    // Retuned: by its frequencies, independently of the time, with the formants' smoothness kept
    // above 8 kHz (as the Pitch plug-in does)
    if (retuned)
        stretch.setTransposeFactor ((float) pitchRatio, (float) (8000.0 / rate));

    std::vector<float*> inPointers, outPointers;

    for (size_t c = 0; c < channels; ++c)
    {
        inPointers.push_back (in[c].data());
        outPointers.push_back (stretched[c].data());
    }

    if (! stretch.exact (inPointers, (int) inLength, outPointers, (int) outLength))
    {
        // Too short for the stretcher: resampled instead, changing its pitch
        for (size_t c = 0; c < channels; ++c)
        {
            for (size_t i = 0; i < outputLength; ++i)
            {
                const double x = (double) i / scale;
                const auto a = (size_t) x;
                const auto frac = (float) (x - (double) a);
                out[c][i] = loop[c][a % cycle] * (1.0f - frac) + loop[c][(a + 1) % cycle] * frac;
            }
        }

        return out;
    }

    // The middle; its last part crossfaded into what came just before its start, which runs on into it
    const auto seam = std::min (outWrap, std::max<size_t> (1, outputLength / 8));

    for (size_t c = 0; c < channels; ++c)
    {
        for (size_t i = 0; i < outputLength; ++i)
        {
            float x = stretched[c][outWrap + i];

            if (i + seam >= outputLength && seam > 0)
            {
                const auto k = i + seam - outputLength;         // 0 to seam - 1
                const float toBefore = (float) (k + 1) / (float) (seam + 1);
                const float before = stretched[c][outWrap + i - outputLength];
                x = x * (1.0f - toBefore) + before * toBefore;
            }

            out[c][i] = x;
        }
    }

    return out;
}

//==============================================================================
/** One cycle at a new tempo and pitch, by the method given: `outputLength` samples for the loop's
    `sourceCycle`, its frequencies times `pitchRatio`. The same length and pitch is a copy of the cycle
    (a tail folded onto its start). */
inline Channels render (Method method, const Channels& source, double sourceCycle, const std::vector<size_t>& onsets,
                        size_t outputLength, double rate, double pitchRatio = 1.0)
{
    if (method == Method::slices)
        return renderSlices (source, sourceCycle, onsets, outputLength, rate, {}, pitchRatio);

    return renderStretch (source, sourceCycle, outputLength, rate, pitchRatio);
}

/** A shift in semitones as a frequency ratio. */
inline double ratioOf (double semitones)   { return std::pow (2.0, semitones / 12.0); }
} // namespace LoopRender
