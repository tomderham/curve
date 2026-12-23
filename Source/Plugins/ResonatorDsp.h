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
#include <vector>

#include "PreviewSpectrum.h"

//==============================================================================
/**
    The Resonator node's processing: five tuned resonators, as in the late-1980s rack effects
    that had them, each ringing at a note of a chord when something is played into them.

    Each resonator is a feedback comb: a delay of one period of its note, fed back on itself, so
    it rings at the note and its harmonics, like a plucked string. In the loop, a one-pole
    low-pass (Tone) lets the upper harmonics die sooner. The delay is read with a 4-point Lagrange
    interpolator and set so that the whole loop, the low-pass included, is exactly one period at
    the note: it stays in tune at any Tone. The loop also needs a DC blocker: the low-pass passes
    0 Hz more than the note, so with the gain the note needs for a long Decay, the loop would grow
    at 0 Hz. But a filter in the loop shifts the phase differently at each harmonic, pulling the
    harmonics off the note's, and at a long Decay each rings in a band narrower than a hertz: a
    played note's harmonics would miss them. So the loop's blocker is set as low as keeps the loop
    stable, which depends on how far the gain is over 1: at most 1/512 of the note (within half a
    cent at the harmonics), down to about 1/40 at the darkest Tone, where the harmonics die at
    once anyway. Further DC blockers, at 5 Hz, are on the input and the output, outside the loop.
    The loop gain is set so the note falls 60 dB in Decay's time, and no harmonic outlasts it. The input into each is scaled
    by the comb's power gain over its harmonics, for an even level whatever Decay and Tone: a
    broadband sound (a drum, say) comes out somewhat under its own, and notes the chord has,
    which build up in the combs, somewhat over it.

    The input (both sides summed, for a stereo input) goes into all five; Spread pans them from
    the center out to the sides. Mix sets the dry against the wet, equal-power. The wet is soft-
    limited near full scale, as a resonance can build up a long way on a held note at its pitch.

    A new note glides there over about 20 ms (the delay slides, so a ringing note bends to it).
    Sample-rate independent, no latency, no allocation after prepare(). Sleeps while the input
    and the rings are silent.
*/
namespace ResonatorDsp
{
constexpr double pi = 3.14159265358979323846;
constexpr int voices = 5;

/** Notes as MIDI note numbers (60 is middle C, C4). The knobs cover C1 to C6, as the hardware's
    tuning did; Transpose can take them an octave further either way. */
constexpr int lowestKnobNote = 24, highestKnobNote = 84;
constexpr double lowestNote = 12.0, highestNote = 96.0;
constexpr double minDecaySeconds = 0.1, maxDecaySeconds = 30.0;
constexpr double glideSeconds = 0.02;

inline double noteHz (double note) noexcept    { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }

//==============================================================================
struct Controls
{
    std::array<double, voices> notes { 48.0, 55.0, 62.0, 64.0, 67.0 };   // C3 G3 D4 E4 G4: C Add9 on the Chord menu
    double transpose = 0.0;        // semitones
    double decaySeconds = 3.0;     // RT60 of each note
    double tone = 0.5;             // 0 dark (nearly a sine) .. 1 bright (every harmonic rings)
    double spread = 0.6;           // 0 all in the center .. 1 out to the sides
    double mix = 0.5;              // 0 dry .. 1 wet, equal-power
};

//==============================================================================
/** The Chord menu's chords: five notes each, as semitones above the root, voiced across about two
    octaves so each resonator stands apart. */
struct Chord
{
    const char* name;
    std::array<int, voices> intervals;
};

inline const std::array<Chord, 14>& chords() noexcept
{
    static const std::array<Chord, 14> list {{
        { "Major",      { 0, 7, 12, 16, 19 } },
        { "Minor",      { 0, 7, 12, 15, 19 } },
        { "Sus2",       { 0, 7, 12, 14, 19 } },
        { "Sus4",       { 0, 7, 12, 17, 19 } },
        { "7",          { 0, 7, 10, 16, 19 } },
        { "Maj7",       { 0, 7, 11, 16, 19 } },
        { "m7",         { 0, 7, 10, 15, 19 } },
        { "Add9",       { 0, 7, 14, 16, 19 } },
        { "Maj9",       { 0, 7, 11, 14, 16 } },
        { "m9",         { 0, 7, 10, 14, 15 } },
        { "11",         { 0, 7, 10, 14, 17 } },
        { "m11",        { 0, 7, 10, 15, 17 } },
        { "Fifths",     { 0, 7, 12, 19, 24 } },
        { "Octaves",    { 0, 12, 24, 36, 48 } },
    }};
    return list;
}

/** A chord's notes from a root (MIDI note), each kept within the knobs' range by octaves. */
inline std::array<int, voices> chordNotes (int root, size_t chord) noexcept
{
    const auto& c = chords()[std::min (chord, chords().size() - 1)];
    std::array<int, voices> notes {};
    for (size_t i = 0; i < (size_t) voices; ++i)
    {
        int n = root + c.intervals[i];
        while (n > highestKnobNote) n -= 12;
        while (n < lowestKnobNote)  n += 12;
        notes[i] = n;
    }
    return notes;
}

//==============================================================================
/** One resonator: its comb, its loop's filters, and the glides of its settings. */
class Voice
{
public:
    void allocate (double sampleRate)
    {
        // A period at the lowest note, with room for the interpolator
        const int longest = (int) std::ceil (sampleRate / noteHz (lowestNote)) + 8;
        int size = 8;
        while (size < longest)
            size *= 2;
        line.assign ((size_t) size, 0.0f);
        mask = size - 1;
    }

    bool isAllocated() const noexcept { return ! line.empty(); }

    void clear() noexcept
    {
        std::fill (line.begin(), line.end(), 0.0f);
        write = 0;
        lowState = blockIn = blockOut = 0.0f;
    }

    /** Works out the targets for a note (Hz), Tone, Decay (s) at a sample rate (only when one of
        them has changed: it sums over the harmonics). */
    void setTargets (double hz, double tone, double decaySeconds, double sampleRate) noexcept
    {
        const std::array<double, 4> settings { hz, tone, decaySeconds, sampleRate };
        if (settings == lastSettings)
            return;
        lastSettings = settings;

        const double period = sampleRate / hz;
        const double w = 2.0 * pi * hz / sampleRate;

        // Tone: the low-pass's corner from about 3 to about 100 times the note, capped below Nyquist
        const double lowHz = std::min (hz * std::pow (2.0, 1.5 + 5.2 * std::clamp (tone, 0.0, 1.0)), 0.45 * sampleRate);
        const double a = std::exp (-2.0 * pi * lowHz / sampleRate);
        const int harmonics = std::max (1, (int) (0.5 * sampleRate / hz));
        const double perPeriod = std::min (std::pow (10.0, -3.0 / (hz * std::clamp (decaySeconds, minDecaySeconds, maxDecaySeconds))), 0.99999);

        // The loop's DC blocker: as low as keeps the loop under 1 where its phase comes round to 0
        // below the note, which is about 1 - 2.4 / ratio of the blocker's gain, for a blocker at
        // the note / ratio
        // The low-pass is strongest at its lowest harmonic: a one-pole's gain only falls up to Nyquist
        const double lowPassStrongest = std::abs ((1.0 - a) / (1.0 - a * std::polar (1.0, -w)));
        const double overOne = perPeriod / std::max (lowPassStrongest, 1e-6);
        constexpr double margin = 0.002, highestRatio = 512.0;
        const double ratio = overOne <= 1.0 - margin ? highestRatio
                                                     : std::min (highestRatio, 2.4 / (1.0 - (1.0 - margin) / overOne));
        const double r = std::exp (-2.0 * pi * (hz / ratio) / sampleRate);

        const auto responseAt = [a, r] (std::complex<double> z1)
        {
            return (1.0 - a) / (1.0 - a * z1) * (1.0 - z1) / (1.0 - r * z1);
        };
        const auto response = [&responseAt] (double radians) { return responseAt (std::polar (1.0, -radians)); };

        // At every harmonic: z^-k by turning a phasor, rather than a sine and cosine each (thousands
        // of harmonics for a low note at a high rate), set right again now and then
        const std::complex<double> turn = std::polar (1.0, -w);
        const auto forEachHarmonic = [&] (auto&& f)
        {
            std::complex<double> z1 = turn;
            for (int k = 1; k <= harmonics; ++k)
            {
                f (responseAt (z1));
                z1 = (k & 63) == 0 ? std::polar (1.0, -w * (k + 1)) : z1 * turn;
            }
        };

        // The filters' phase delay at the note comes off the delay, so the loop is one period
        const double filterDelay = -std::arg (response (w)) / w;
        targetDelay = std::clamp (period - filterDelay, 2.0, (double) mask - 4.0);

        // The comb rings only at its harmonics: the strongest of them falls 60 dB in Decay
        double strongest = 0.0;
        forEachHarmonic ([&] (std::complex<double> h) { strongest = std::max (strongest, std::abs (h)); });
        const double g = perPeriod / std::max (strongest, 1e-6);

        // A broadband sound comes out at about its own level: each harmonic's power gain, the ring
        // without the input, is loop^2/(1 - loop^2), averaged over the band. Not below 0.01,
        // where at the shortest Decay of a low note the ring is little more than one echo
        double gain = 0.0;
        forEachHarmonic ([&] (std::complex<double> h)
        {
            const double loop = g * std::abs (h);
            gain += loop * loop / std::max (1e-9, 1.0 - loop * loop);
        });
        gain = std::max (0.01, gain / harmonics);

        targetLow = (float) a;
        targetBlock = (float) r;
        targetFeedback = (float) g;

        // For the cap on the loop's gain as the filters glide (see process())
        loopLimit = perPeriod;
        for (size_t k = 0; k < lowHarmonicCos.size(); ++k)
            lowHarmonicCos[k] = std::cos (w * (double) (k + 1));
        // The five share one input, so their outputs add up more than independent ones would. And
        // notes at the resonators' own pitches build up much further than noise does, the more the
        // longer Decay is: partly held back, by 4.4 dB at 3 s, so a longer Decay still rings more
        const double held = std::pow (minDecaySeconds / std::clamp (decaySeconds, minDecaySeconds, maxDecaySeconds), 0.15);
        targetInput = (float) (held / (std::sqrt (gain) * voices));
    }

    /** The loop's gain at its lowest harmonics, where its filters let most through, with the
        filters as they are now, squared. */
    double lowHarmonicsGainSquared() const noexcept
    {
        const double a = low, r = block;
        double strongest = 0.0;
        for (const double c : lowHarmonicCos)
        {
            const double lowPass = (1.0 - a) * (1.0 - a) / std::max (1e-12, 1.0 - 2.0 * a * c + a * a);
            const double blocker = (2.0 - 2.0 * c) / std::max (1e-12, 1.0 - 2.0 * r * c + r * r);
            strongest = std::max (strongest, lowPass * blocker);
        }
        return strongest;
    }

    void snap() noexcept
    {
        delay = targetDelay;
        low = targetLow;
        block = targetBlock;
        feedback = targetFeedback;
        input = targetInput;
    }

    float process (float x, float glide) noexcept
    {
        delay += glide * (targetDelay - delay);
        low += glide * (targetLow - low);
        block += glide * (targetBlock - block);
        feedback += glide * (targetFeedback - feedback);
        input += glide * (targetInput - input);

        // The delayed loop, read between samples (4-point Lagrange)
        const int whole = (int) delay;
        const float t = (float) (delay - whole);
        const float x0 = line[(size_t) ((write - whole + 1) & mask)];     // delay - 1
        const float x1 = line[(size_t) ((write - whole) & mask)];         // delay
        const float x2 = line[(size_t) ((write - whole - 1) & mask)];     // delay + 1
        const float x3 = line[(size_t) ((write - whole - 2) & mask)];     // delay + 2
        const float d = t;
        const float read = x0 * (-d * (d - 1.0f) * (d - 2.0f) / 6.0f)
                         + x1 * ((d + 1.0f) * (d - 1.0f) * (d - 2.0f) / 2.0f)
                         + x2 * (-(d + 1.0f) * d * (d - 2.0f) / 2.0f)
                         + x3 * ((d + 1.0f) * d * (d - 1.0f) / 6.0f);

        // Tone, then the DC blocker
        lowState = (1.0f - low) * read + low * lowState;
        const float blocked = lowState - blockIn + block * blockOut;
        blockIn = lowState;
        blockOut = blocked;

        // Only the ring comes out, not the input that goes into the loop with it: otherwise the
        // five would pass the dry sound through, and at Mix 100% the note would still be heard
        // The filters and the feedback glide apart, and a feedback still on its way down from a
        // darker Tone, with the low-pass already opening, would take the loop over 1 for a moment
        // and swell: capped so the lowest harmonics never ring longer than Decay asks
        const double strongest = lowHarmonicsGainSquared();
        const double loop = (double) feedback * (double) feedback * strongest;
        const float capped = loop > loopLimit * loopLimit ? (float) (loopLimit / std::sqrt (strongest)) : feedback;
        const float ring = capped * blocked;
        line[(size_t) write] = ring + input * x;
        write = (write + 1) & mask;
        return ring;
    }

private:
    std::vector<float> line;
    int mask = 0, write = 0;
    float lowState = 0.0f, blockIn = 0.0f, blockOut = 0.0f;
    double delay = 2.0, targetDelay = 2.0;
    std::array<double, 4> lastSettings { -1.0, -1.0, -1.0, -1.0 };   // note, Tone, Decay, rate
    float low = 0.0f, block = 0.0f, feedback = 0.0f, input = 0.0f;
    double loopLimit = 1.0;                               // the loop's gain per period Decay asks for
    std::array<double, 3> lowHarmonicCos { 1.0, 1.0, 1.0 };
    float targetLow = 0.0f, targetBlock = 0.0f, targetFeedback = 0.0f, targetInput = 0.0f;
};

/** Where Spread puts each resonator, from -1 (left) to 1 (right), at full Spread: the first two
    out to the sides, the next two halfway, the last in the center. */
constexpr std::array<double, voices> panPositions { -1.0, 1.0, -0.5, 0.5, 0.0 };

/** Near full scale the wet bends over to +-1: below 0.5 it's untouched. */
inline float softLimit (float x) noexcept
{
    const float a = std::abs (x);
    if (a <= 0.5f)
        return x;
    return std::copysign (0.5f + 0.5f * std::tanh ((a - 0.5f) * 2.0f), x);
}

//==============================================================================
class Resonator
{
public:
    void setControls (const Controls& c) noexcept    { controls = c; }
    const Controls& getControls() const noexcept     { return controls; }

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        for (auto& v : voiceArray)
            v.allocate (sampleRate);
        glide = (float) (1.0 - std::exp (-1.0 / (glideSeconds * sampleRate)));
        dcPole = (float) std::exp (-2.0 * pi * dcBlockHz / sampleRate);
        reset();
    }

    void reset() noexcept
    {
        for (auto& v : voiceArray)
            v.clear();
        updateTargets();
        for (auto& v : voiceArray)
            v.snap();
        pans = panTargets;
        dryGain = dryTarget;
        wetGain = wetTarget;
        inputBlocker = leftBlocker = rightBlocker = {};
        quietSamples = 0;
        asleep = true;
    }

    /** Processes in place: left and right are the output; with monoInput, the input is in left only. */
    void process (float* left, float* right, bool monoInput, int numSamples) noexcept
    {
        if (! voiceArray[0].isAllocated())   // not yet prepared: the input passes through
            return;

        // A NaN or infinity let in would stay in the filters for good: silence instead
        for (int n = 0; n < numSamples; ++n)
        {
            if (! std::isfinite (left[n]))
                left[n] = 0.0f;
            if (! monoInput && ! std::isfinite (right[n]))
                right[n] = 0.0f;
        }

        updateTargets();

        if (asleep && peak (left, right, monoInput, numSamples) < silence)
        {
            // Nothing ringing and nothing in: the dry only, at the controls as they are
            for (auto& v : voiceArray)
                v.snap();
            pans = panTargets;
            dryGain = dryTarget;
            wetGain = wetTarget;
            for (int n = 0; n < numSamples; ++n)
            {
                const float l = left[n], r = monoInput ? l : right[n];
                left[n] = dryGain * l;
                right[n] = dryGain * r;
            }
            return;
        }
        asleep = false;

        float wetPeak = 0.0f, inputPeak = 0.0f;
        for (int n = 0; n < numSamples; ++n)
        {
            const float inL = left[n], inR = monoInput ? inL : right[n];
            inputPeak = std::max (inputPeak, std::max (std::abs (inL), std::abs (inR)));
            const float x = inputBlocker.process (monoInput ? inL : 0.5f * (inL + inR), dcPole);

            dryGain += glide * (dryTarget - dryGain);
            wetGain += glide * (wetTarget - wetGain);

            float wetL = 0.0f, wetR = 0.0f;
            for (size_t k = 0; k < (size_t) voices; ++k)
            {
                const float y = voiceArray[k].process (x, glide);
                pans[k][0] += glide * (panTargets[k][0] - pans[k][0]);
                pans[k][1] += glide * (panTargets[k][1] - pans[k][1]);
                wetL += pans[k][0] * y;
                wetR += pans[k][1] * y;
            }
            wetL = leftBlocker.process (wetL, dcPole);
            wetR = rightBlocker.process (wetR, dcPole);
            wetPeak = std::max (wetPeak, std::max (std::abs (wetL), std::abs (wetR)));

            left[n] = dryGain * inL + wetGain * softLimit (wetL);
            right[n] = dryGain * inR + wetGain * softLimit (wetR);
        }

        quietSamples = (wetPeak < silence && inputPeak < silence) ? quietSamples + numSamples : 0;
        if (quietSamples > (int) (0.5 * sampleRate))
            reset();     // asleep, the rings empty
    }

    bool isAsleep() const noexcept    { return asleep; }

    /** A resonator's note now (MIDI note number), Transpose included and limited to the range. */
    double noteOf (size_t k) const noexcept
    {
        return std::clamp (controls.notes[k] + controls.transpose, lowestNote, highestNote);
    }

private:
    static constexpr float silence = 1.0e-5f;     // -100 dBFS
    static constexpr double dcBlockHz = 5.0;      // under the lowest note, C0 at 16 Hz

    /** A one-pole DC blocker, outside the loops. */
    struct DcBlocker
    {
        float in = 0.0f, out = 0.0f;
        float process (float x, float pole) noexcept
        {
            out = x - in + pole * out;
            in = x;
            return out;
        }
    };
    DcBlocker inputBlocker, leftBlocker, rightBlocker;
    float dcPole = 0.0f;

    void updateTargets() noexcept
    {
        for (size_t k = 0; k < (size_t) voices; ++k)
        {
            voiceArray[k].setTargets (noteHz (noteOf (k)), controls.tone, controls.decaySeconds, sampleRate);

            // Equal-power pan, at 1 on each side in the center
            const double position = std::clamp (controls.spread, 0.0, 1.0) * panPositions[k];
            const double angle = 0.25 * pi * (position + 1.0);
            panTargets[k] = { (float) (std::sqrt (2.0) * std::cos (angle)), (float) (std::sqrt (2.0) * std::sin (angle)) };
        }
        const double m = std::clamp (controls.mix, 0.0, 1.0);
        dryTarget = (float) std::cos (0.5 * pi * m);
        wetTarget = (float) std::sin (0.5 * pi * m);
    }

    static float peak (const float* left, const float* right, bool monoInput, int numSamples) noexcept
    {
        float p = 0.0f;
        for (int n = 0; n < numSamples; ++n)
            p = std::max (p, std::abs (left[n]));
        if (! monoInput)
            for (int n = 0; n < numSamples; ++n)
                p = std::max (p, std::abs (right[n]));
        return p;
    }

    Controls controls;
    double sampleRate = 48000.0;
    std::array<Voice, voices> voiceArray;
    std::array<std::array<float, 2>, voices> pans {}, panTargets {};
    float glide = 0.001f, dryGain = 1.0f, wetGain = 0.0f, dryTarget = 1.0f, wetTarget = 0.0f;
    int quietSamples = 0;
    bool asleep = true;
};
//==============================================================================
/** For a picture of the chord: pink noise at -18 dBFS through the resonators alone (Mix at
    100%), at 32 kHz, after they've had time to build up (up to 3 s). Returns the level in
    `points` bands from PreviewSpectrum::lowHz to highHz, each a quarter tone wide, in dB, the
    noise's own average at 0. */
inline std::vector<float> previewSpectrum (Controls controls, int points)
{
    constexpr double rate = 32000.0;
    controls.mix = 1.0;
    const int settle = (int) (std::min (3.0, 0.5 * controls.decaySeconds) * rate);
    const int length = settle + PreviewSpectrum::frameLength * 3;
    const auto input = PreviewSpectrum::pinkNoise (length, -18.0);
    auto left = input, right = input;

    Resonator resonator;
    resonator.setControls (controls);
    resonator.prepare (rate);
    constexpr int block = 256;
    for (int at = 0; at < length; at += block)
        resonator.process (left.data() + at, right.data() + at, false, std::min (block, length - at));

    // Both sides, as one: the mono sum's level, whatever Spread
    for (size_t n = 0; n < left.size(); ++n)
        left[n] = 0.5f * (left[n] + right[n]);
    const auto noise = PreviewSpectrum::bandLevels (input, (size_t) settle, rate, points, 1.0 / 24.0);
    auto out = PreviewSpectrum::bandLevels (left, (size_t) settle, rate, points, 1.0 / 24.0);
    PreviewSpectrum::relativeTo (noise, { &out });
    return out;
}
} // namespace ResonatorDsp
