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

#include "PitchDsp.h"
#include "TunerDsp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <vector>

/**
    Chord detection in full mixes, around a neural network that's given from outside (see ChordModel.h).

    ConstantQ: the network's input, 144 log magnitudes from C1 up, 24 to the octave, for a moment in the
    audio. The network was trained on librosa's cqt at 22,050 Hz, and this gives the same numbers from
    audio at any rate, for a recording tuned any number of cents from A4 = 440 Hz.

    Detector: takes the audio as it comes, follows its tuning, runs the network over the last ten seconds
    a few times a second, and settles each moment's chord once it has heard `lookahead` seconds past it.

    Neither is for the audio thread.
*/
namespace ChordDsp
{
constexpr double pi = 3.14159265358979323846;

constexpr int numBins = 144;            // six octaves of quarter tones
constexpr int numFrames = 108;          // the network's window: ten seconds
constexpr int numChords = 170;          // 12 roots of 14 qualities, then unknown, then none
constexpr int unknownChord = 168, noChord = 169;
constexpr double frameSeconds = 2048.0 / 22050.0;

//==============================================================================
enum Quality { minorTriad, majorTriad, diminished, augmented, minor6, major6, minor7, minorMajor7, major7, dominant7,
               diminished7, halfDiminished7, sus2, sus4, numQualities };

inline bool isChord (int chord) noexcept      { return chord >= 0 && chord < unknownChord; }
inline int rootOf (int chord) noexcept        { return isChord (chord) ? chord / numQualities : -1; }
inline int qualityOf (int chord) noexcept     { return isChord (chord) ? chord % numQualities : -1; }

/** Where a pitch class is on the line of fifths, from Db (-5) through C (0) to F# (6). */
inline int fifthsOf (int pitchClass) noexcept
{
    const int p = pitchClass * 7 % 12;
    return p > 6 ? p - 12 : p;
}

/** A major key, by its tonic's place on the line of fifths, whose chords, those borrowed from its minor
    too, are all named in sharps: E. */
constexpr int keyOfSharps = 4;

/** What a black note is called: as its key has it, or always one way. */
enum class Accidentals { fromKey, sharps, flats };

/** As it's written on a chart, e.g. "F#m7", or "E/D#" given a bass, a pitch class from C; empty for none,
    "?" for one outside the vocabulary. The key, a major one's tonic (its relative minor's the same) by
    its place on the line of fifths, from -7 to 7, chooses between sharps and flats, unless it's to be
    one or the other. With no third it's a fifth, e.g. "E5". */
inline std::string chordName (int chord, int bass = -1, int tonic = keyOfSharps, Accidentals accidentals = Accidentals::fromKey, bool noThird = false)
{
    if (chord == unknownChord) return "?";
    if (! isChord (chord)) return {};

    static const char* const all[] { "m", "", "dim", "aug", "m6", "6", "m7", "m(maj7)", "maj7", "7", "dim7", "m7b5", "sus2", "sus4" };

    const std::string suffix = noThird ? "5" : all[qualityOf (chord)];

    // By place on the line of fifths; those past A# or Gb, e.g. E#, as the white note they are
    const auto nameOf = [] (int place)
    {
        static const char* const names[] { "Gb", "Db", "Ab", "Eb", "Bb", "F", "C", "G", "D", "A", "E", "B", "F#", "C#", "G#", "D#", "A#" };
        return names[(place > 10 ? place - 12 : place < -6 ? place + 12 : place) + 6];
    };

    if (accidentals != Accidentals::fromKey)
    {
        // All twelve from F to A#, or from Gb to B
        const int first = accidentals == Accidentals::sharps ? -1 : -6;
        const auto plain = [&] (int pitchClass) { return std::string (nameOf (first + ((pitchClass * 7 - first) % 12 + 12) % 12)); };
        return plain (rootOf (chord)) + suffix + (bass >= 0 ? "/" + plain (bass) : std::string());
    }

    // A key's notes and its usual borrowed ones run from its flat second to its sharp fourth; but a
    // diminished chord most often leads up to the next, so its root is a sharp
    const int root = rootOf (chord), quality = qualityOf (chord);
    const bool leads = quality == diminished || quality == diminished7 || quality == halfDiminished7;
    const int lowest = tonic - (leads ? 1 : 5);
    const int place = lowest + ((root * 7 - lowest) % 12 + 12) % 12;
    const std::string name = std::string (nameOf (place)) + suffix;

    if (bass < 0)
        return name;

    // The bass by its interval, e.g. always E/G#, never E/Ab
    static const int intervals[] { 0, -5, 2, -3, 4, -1, -6, 1, -4, 3, -2, 5 };
    const int interval = (bass - root + 12) % 12;
    return name + "/" + nameOf (place + (interval == 8 && quality == augmented ? 8 : intervals[interval]));
}

/** The chord, or bass, some semitones down: the shape played for it with a capo at that fret. */
inline int chordDown (int chord, int semitones) noexcept
{
    return isChord (chord) ? ((rootOf (chord) - semitones) % 12 + 12) % 12 * numQualities + qualityOf (chord) : chord;
}

inline int noteDown (int pitchClass, int semitones) noexcept
{
    return pitchClass < 0 ? pitchClass : ((pitchClass - semitones) % 12 + 12) % 12;
}

/** As research datasets label it, e.g. "F#:min7", or "E:maj/7" given a bass, a pitch class from C. */
inline std::string chordLabel (int chord, int bass = -1, bool noThird = false)
{
    if (chord == unknownChord) return "X";
    if (! isChord (chord)) return "N";

    static const char* const qualities[] { "min", "maj", "dim", "aug", "min6", "maj6", "min7", "minmaj7", "maj7", "7", "dim7", "hdim7", "sus2", "sus4" };
    static const char* const degrees[] { "1", "b2", "2", "b3", "3", "4", "b5", "5", "#5", "6", "b7", "7" };
    return chordName (rootOf (chord) * numQualities + majorTriad) + ":" + (noThird ? "5" : qualities[qualityOf (chord)])
           + (bass >= 0 ? std::string ("/") + degrees[(bass - rootOf (chord) + 12) % 12] : std::string());
}

/** The semitones from a chord's root to its seventh, or -1 if it has none. */
inline int seventhOf (int chord) noexcept
{
    switch (qualityOf (chord))
    {
        case minorMajor7: case major7:                            return 11;
        case minor7: case dominant7: case halfDiminished7:        return 10;
        default:                                                  return -1;
    }
}

/** The bass note in each of a window of frames of the constant-Q's features, a pitch class from C, or -1
    where there's none that stands out. */
inline void findBass (const float* features, std::array<int, numFrames>& out)
{
    // Semitones from D#1 to D#3, each by how far it stands above the quarter tones beside it
    constexpr int lowest = 3, highest = 27;
    std::array<std::array<float, 12>, numFrames> notes {};

    for (int f = 0; f < numFrames; ++f)
    {
        const float* const row = features + f * numBins;
        for (int n = lowest; n <= highest; ++n)
            notes[(size_t) f][(size_t) (n % 12)] += std::max (0.0f, std::exp (row[2 * n]) - 0.5f * (std::exp (row[2 * n - 1]) + std::exp (row[2 * n + 1])));
    }

    const float loudest = std::exp (*std::max_element (features, features + numFrames * numBins));

    for (int f = 0; f < numFrames; ++f)
    {
        // Averaged over half a second
        std::array<float, 12> sum {};
        for (int g = std::max (0, f - 2); g <= std::min (numFrames - 1, f + 2); ++g)
            for (size_t n = 0; n < 12; ++n)
                sum[n] += 0.2f * notes[(size_t) g][n];

        const auto top = std::max_element (sum.begin(), sum.end());
        float second = 0.0f;
        for (auto i = sum.begin(); i != sum.end(); ++i)
            if (i != top) second = std::max (second, *i);

        out[(size_t) f] = *top >= 2.0f * second && *top > 0.02f * loudest ? (int) (top - sum.begin()) : -1;
    }
}

//==============================================================================
/**
    A constant-Q transform with librosa's scaling: each bin's Hann window is Q periods long, and its
    magnitude is the windowed mean times the square root of the window's length at 22,050 Hz. One long
    FFT for all the bins, with each bin's window applied to the spectrum, where it's only a few points wide.
*/
class ConstantQ
{
public:
    void prepare (double newRate)
    {
        rate = newRate;
        int size = 1;
        while (size < windowSeconds (0, -50.0) * rate + 2.0) size <<= 1;
        fft.prepare (size);
        buffer.assign ((size_t) size, {});
        setTuning (0.0);
    }

    /** Where the recording's A4 is, in cents from 440 Hz. */
    void setTuning (double newCents)
    {
        cents = newCents;
        const int size = fft.getSize();

        for (int bin = 0; bin < numBins; ++bin)
        {
            // A Hann window's spectrum is known in closed form, so no transform is needed: three
            // Dirichlet kernels, centered on the bin's frequency. The window is centered on the
            // buffer's middle, so all of it's real, but for the alternating sign that moves it there
            const double length = windowSeconds (bin, cents) * rate;
            const double center = frequency (bin, cents) * size / rate;       // in FFT bins
            const double reach = 6.0 * size / length;                         // to the third sidelobe, about 50 dB down
            auto& k = kernels[(size_t) bin];
            k.first = std::max (1, (int) std::ceil (center - reach));
            const int last = std::min (size / 2 - 1, (int) std::floor (center + reach));
            k.weights.resize ((size_t) std::max (0, last - k.first + 1));

            const double scale = std::sqrt (windowSeconds (bin, cents) * modelRate) / size;

            for (size_t i = 0; i < k.weights.size(); ++i)
            {
                const double x = (k.first + (double) i - center) * length / size;    // in the window's own bins
                k.weights[i] = (float) (hannSpectrum (x) * scale * ((k.first + (int) i) % 2 == 0 ? 1.0 : -1.0));
            }
        }
    }

    double getTuning() const noexcept { return cents; }

    /** How far to each side of its middle a frame hears, in samples. */
    int getReach() const noexcept { return (int) std::ceil (0.5 * windowSeconds (0, cents) * rate); }

    /** Fills numBins log magnitudes. `sampleAt (i)` gives the audio, i from -getReach() to getReach()
        around the frame's middle, and 0 where there's none. */
    template <typename SampleAt>
    void analyse (SampleAt&& sampleAt, float* out)
    {
        const int size = fft.getSize(), reach = std::min (getReach(), size / 2 - 1);
        std::fill (buffer.begin(), buffer.end(), std::complex<double>());
        for (int i = -reach; i <= reach; ++i)
            buffer[(size_t) (size / 2 + i)] = (double) sampleAt (i);

        fft.forward (buffer.data());

        for (int bin = 0; bin < numBins; ++bin)
        {
            const auto& k = kernels[(size_t) bin];
            std::complex<double> sum;
            for (size_t i = 0; i < k.weights.size(); ++i)
                sum += buffer[(size_t) k.first + i] * (double) k.weights[i];
            out[bin] = (float) std::log (std::abs (sum) + 1.0e-6);
        }
    }

    static double frequency (int bin, double cents) noexcept    { return 440.0 * std::exp2 ((bin - 90) / 24.0 + cents / 1200.0); }   // C1 is 45 semitones below A4

private:
    static constexpr double modelRate = 22050.0;

    struct Kernel { int first = 0; std::vector<float> weights; };

    double rate = 48000.0, cents = 0.0;
    TunerDsp::Fft fft;
    std::vector<std::complex<double>> buffer;
    std::array<Kernel, numBins> kernels;

    static double windowSeconds (int bin, double cents) noexcept
    {
        const double r = std::exp2 (2.0 / 24.0);
        return (r + 1.0) / (r - 1.0) / frequency (bin, cents);
    }

    static double sinc (double x) noexcept    { return std::abs (x) < 1.0e-9 ? 1.0 : std::sin (pi * x) / (pi * x); }

    // Of a Hann window whose sum is 1, x bins of its own length from its center
    static double hannSpectrum (double x) noexcept    { return sinc (x) + 0.5 * (sinc (x - 1.0) + sinc (x + 1.0)); }
};

//==============================================================================
struct Change
{
    double start = 0.0;             // seconds
    int chord = noChord;
    int bass = -1;                  // a pitch class from C, if it isn't the chord's root
    std::array<int8_t, 12> tonics {};    // to name it in, as Speller has it, by how many semitones down it's shown
    int found = noChord;            // the chord as the network has it, before Thirds
    bool noThird = false;           // only a root and fifth; the chord's then major
};

//==============================================================================
/** A chord's notes, in semitones from its root; a triad's fifth twice. */
inline const std::array<int, 4>& tonesOf (int chord) noexcept
{
    static const std::array<int, 4> tones[] { { 0, 3, 7, 7 }, { 0, 4, 7, 7 }, { 0, 3, 6, 6 }, { 0, 4, 8, 8 }, { 0, 3, 7, 9 }, { 0, 4, 7, 9 }, { 0, 3, 7, 10 },
                                              { 0, 3, 7, 11 }, { 0, 4, 7, 11 }, { 0, 4, 7, 10 }, { 0, 3, 6, 9 }, { 0, 3, 6, 10 }, { 0, 2, 7, 7 }, { 0, 5, 7, 7 } };
    return tones[qualityOf (chord)];
}

inline bool isInKey (int note, int majorKey) noexcept    { return (0b101010110101 >> ((note - majorKey + 12) % 12) & 1) != 0; }

/** The major key, by its tonic, that the last minute or two's chords fit best, its relative minor being
    taken as the same; for naming them. The current one's kept unless another's clearly better; -1 if
    there isn't one yet, as is returned if there are no chords. Both are as shown some semitones down, as
    which key has the fewest sharps or flats depends on that. */
inline int findKey (const std::vector<Change>& changes, double settled, int current, int down = 0)
{
    std::array<double, 12> fit {};
    double end = settled;

    for (auto c = changes.rbegin(); c != changes.rend() && settled - end < 120.0; end = c->start, ++c)
        if (isChord (c->chord) && end > c->start)
        {
            const double weight = (end - c->start) * std::exp ((end - settled) / 45.0);
            for (int key = 0; key < 12; ++key)
                for (const int tone : tonesOf (c->chord))
                    if (isInKey (rootOf (c->chord) + tone - down + 12, key))
                        fit[(size_t) key] += weight;
        }

    // Of those that fit as well, the one with the fewest sharps or flats
    int best = 0;
    for (int key = 1; key < 12; ++key)
        if (const double more = fit[(size_t) key] - fit[(size_t) best], close = 1.0e-6 * fit[(size_t) best];
            more > close || (more > -close && std::abs (fifthsOf (key)) < std::abs (fifthsOf (best))))
            best = key;

    if (fit[(size_t) best] <= 0.0 || (current >= 0 && fit[(size_t) best] < 1.05 * fit[(size_t) current]))
        return current;

    return best;
}

//==============================================================================
/** The minor chord on the same root, or the chord itself if it isn't a major one, or has a major seventh. */
inline int minorOf (int chord) noexcept
{
    switch (qualityOf (chord))
    {
        case majorTriad:    return chord - majorTriad + minorTriad;
        case major6:        return chord - major6 + minor6;
        case dominant7:     return chord - dominant7 + minor7;
        default:            return chord;
    }
}

/** Whether a root's minor third fits the last minute or two's other chords better than its major one does,
    going by the major keys that have each. By the chords as the network has them, so that one put right
    isn't a reason to change the next. */
inline bool minorFits (const std::vector<Change>& changes, double settled, int root)
{
    std::array<double, 2> best {};
    for (int key = 0; key < 12; ++key)
    {
        double fit = 0.0, end = settled;
        for (auto c = changes.rbegin(); c != changes.rend() && settled - end < 120.0; end = c->start, ++c)
            if (isChord (c->found) && rootOf (c->found) != root && end > c->start)
                for (const int tone : tonesOf (c->found))
                    if (isInKey (rootOf (c->found) + tone, key))
                        fit += end - c->start;

        if (isInKey (root, key))
            for (const int third : { 3, 4 })
                if (isInKey (root + third, key))
                    best[(size_t) (third - 3)] = std::max (best[(size_t) (third - 3)], fit);
    }
    return best[0] > 1.02 * best[1];
}

/** Tells a minor chord whose third is seldom played, as where a riff or bare fifths stand for it, from the
    major one the network takes it for: a low note's own overtones have a faint major third in them. So a
    minor third that's clearly played in the bass, now and then, is remembered for its root as the song
    goes on, and counts once the network has taken the chord for the minor one somewhere in it too. Not one
    played higher up, nor against the network throughout: in a blues, that's a riff over a chord that
    really is major. */
class Thirds
{
public:
    /** How far each frame's low notes stand out, by pitch class, against its strongest. */
    using Notes = std::array<std::array<float, 12>, numFrames>;

    static void find (const float* features, Notes& out)
    {
        for (int f = 0; f < numFrames; ++f)
        {
            const float* const row = features + f * numBins;
            auto& notes = out[(size_t) f];
            notes.fill (0.0f);
            for (int n = lowest; n <= highest; ++n)
                notes[(size_t) (n % 12)] += std::max (0.0f, std::exp (row[2 * n]) - 0.5f * (std::exp (row[2 * n - 1]) + std::exp (row[2 * n + 1])));

            // None, if there's no bass to speak of
            const float strongest = *std::max_element (notes.begin(), notes.end());
            const bool isThere = strongest > 0.1f * std::exp (*std::max_element (row, row + numBins));
            for (auto& n : notes) n = isThere ? n / strongest : 0.0f;
        }
    }

    struct Heard
    {
        double minor = 0.0, major = 0.0, taken = 0.0;

        /** With the network's log probabilities for the frame. */
        void add (const std::array<float, 12>& notes, const float* chances, int root) noexcept
        {
            const auto chance = [&] (int quality) { return std::exp (chances[root * numQualities + quality]); };
            if (chance (minorTriad) + chance (minor6) + chance (minor7) > chance (majorTriad) + chance (major6) + chance (dominant7))
                taken += 1.0;

            minor += std::max (0.0f, notes[(size_t) ((root + 3) % 12)] - clear);
            major += std::max (0.0f, notes[(size_t) ((root + 4) % 12)] - clear);
        }

        bool wasTaken() const noexcept   { return taken > takenEnough; }
        bool isMinor() const noexcept    { return minor > enough && minor > 2.5 * major && wasTaken(); }
    };

    /** One more frame has passed. */
    void fade() noexcept
    {
        for (auto& h : heard) { h.minor *= fading; h.major *= fading; h.taken *= fading; }
    }

    Heard& operator[] (int root) noexcept    { return heard[(size_t) root]; }

private:
    static constexpr int lowest = 3, highest = 27;  // semitones from C1: D#1 to D#3, as findBass() has
    static constexpr float clear = 0.4f;            // well above any overtone
    static constexpr double enough = 1.5;           // about a quarter of a second of one as strong as the root
    static constexpr double takenEnough = 4.0;      // frames, about 0.4 s
    static constexpr double fading = 0.9985;        // to a third in a minute

    std::array<Heard, 12> heard {};
};

//==============================================================================
/** Works out which notes are played from a few frames of the constant-Q's features: the ones whose
    overtones, each note's fading away at the same rate, add up closest to what's there. So a low note's
    fifth harmonic, or a distorted fifth's, isn't taken for a major third. */
class Played
{
public:
    Played()
    {
        std::array<std::array<double, numBins>, numNotes> sounds {};
        for (int n = 0; n < numNotes; ++n)
            for (int h = 1; h <= 20; ++h)
            {
                const double at = 2 * n + 24.0 * std::log2 (h);
                for (int bin = std::max (0, (int) at - 1); bin < std::min (numBins, (int) at + 4); ++bin)
                    if (const double off = std::abs (bin - at) / 1.03; off < 2.0)      // as a Hann window has it
                        sounds[(size_t) n][(size_t) bin] += std::pow (0.8, h - 1) * std::pow (0.5 + 0.5 * std::cos (0.5 * pi * off), 2.0);
            }

        spread = sounds;
        for (size_t i = 0; i < numNotes; ++i)
            for (size_t j = 0; j < numNotes; ++j)
                for (size_t bin = 0; bin < numBins; ++bin)
                    shared[i][j] += sounds[i][bin] * sounds[j][bin];
    }

    void clear() noexcept    { sum.fill (0.0); }

    void add (const float* features) noexcept
    {
        // The constant-Q's lower for higher notes, whose windows are shorter
        for (int bin = 0; bin < numBins; ++bin)
            sum[(size_t) bin] += std::exp (features[bin]) * std::exp2 (bin / 48.0);
    }

    struct ThirdsPlayed { double minor = 0.0, major = 0.0; };

    /** How strong a root's thirds are, against the root and its fifth. */
    ThirdsPlayed thirdsOf (int root) const
    {
        std::array<double, numNotes> level {}, wanted {};
        for (size_t n = 0; n < numNotes; ++n)
            for (size_t bin = 0; bin < numBins; ++bin)
                wanted[n] += spread[n][bin] * sum[bin];

        // Least squares with no note below nothing, a note at a time
        for (int round = 0; round < 60; ++round)
            for (size_t i = 0; i < numNotes; ++i)
            {
                double left = wanted[i];
                for (size_t j = 0; j < numNotes; ++j)
                    if (j != i) left -= shared[i][j] * level[j];
                level[i] = std::max (0.0, left / shared[i][i]);
            }

        // From D#1, up to B4 for a major one, as what's left of the overtones is above it, and B5 for a minor one
        const auto played = [&] (int semitones, size_t end)
        {
            double total = 0.0;
            for (size_t n = 3; n < end; ++n)
                if ((int) (n % 12) == (root + semitones) % 12) total += level[n];
            return total;
        };
        const auto third = [&] (int semitones, size_t end) { return played (semitones, end) / (played (0, end) + played (7, end) + 1.0e-9); };
        return { third (3, 60), third (4, 48) };
    }

private:
    static constexpr int numNotes = numBins / 2;
    std::array<std::array<double, numBins>, numNotes> spread {};
    std::array<std::array<double, numNotes>, numNotes> shared {};
    std::array<double, numBins> sum {};
};

//==============================================================================
/** Chooses the key a song's chords are named in, so that each keeps its name. The key as it's found
    wanders to its neighbors and back, and in some songs between one of five flats and one of six sharps,
    which would name the same chord both ways. So it's followed at once only if that renames none of the
    chords named so far, and otherwise once it has been far from the one in use for a while. */
class Speller
{
public:
    /** The key to name a chord in, for chordName(). `key` is as findKey() has it, -1 for none yet. */
    int next (int chord, int key, double time)
    {
        if (! isChord (chord))
            return tonic;

        if (key >= 0)
        {
            // Six sharps or six flats, or one more of either than usual, if that's what it has been
            int usual = fifthsOf (key);
            if (usual == 6 && tonic < 0)
                usual = -6;

            // F# alone could as well be Gb, but is likelier not
            if (! anyNamed && usual == -5 && rootOf (chord) == 6)
                usual = 5;

            const int other = usual > 0 ? usual - 12 : usual + 12;

            if (! renames (usual))                                    follow (usual);
            else if (isNear (other) && ! renames (other))              follow (other);
            else if (isNear (usual) || isNear (other))                 farSince = never;
            else if (farSince < 0.0)                                  farSince = time;
            else if (time - farSince >= farSeconds)
            {
                follow (usual);
                named.fill (false);
            }
        }

        named[kindOf (chord)] = true;
        anyNamed = true;
        return tonic;
    }

private:
    static constexpr double farSeconds = 30.0, never = -1.0;

    int tonic = 0;
    bool anyNamed = false;
    std::array<bool, 24> named {};              // by root, those that lead up to the next apart
    double farSince = never;

    static bool leads (int chord) noexcept
    {
        const int q = qualityOf (chord);
        return q == diminished || q == diminished7 || q == halfDiminished7;
    }

    static size_t kindOf (int chord) noexcept    { return (size_t) (rootOf (chord) + (leads (chord) ? 12 : 0)); }

    void follow (int newTonic) noexcept
    {
        tonic = newTonic;
        farSince = never;
    }

    bool renames (int newTonic) const
    {
        for (int kind = 0; newTonic != tonic && kind < 24; ++kind)
            if (const int chord = kind % 12 * numQualities + (kind < 12 ? majorTriad : diminished);
                named[(size_t) kind] && chordName (chord, -1, newTonic) != chordName (chord, -1, tonic))
                return true;
        return false;
    }

    // Two fifths or less apart, where one's own chords have the same names in the other
    bool isNear (int newTonic) const noexcept    { return std::abs (newTonic) <= 7 && std::abs (newTonic - tonic) <= 2; }
};

//==============================================================================
class Detector
{
public:
    /** Given numFrames x numBins features, oldest frame first, fills numFrames x numChords log
        probabilities. False if it couldn't. */
    using Network = std::function<bool (const float* features, float* logProbabilities)>;

    /** A chord from `start`, in seconds since prepare or reset, until the next one's. */
    using Change = ChordDsp::Change;

    struct Settings
    {
        double lookahead = 2.0;         // seconds heard past a moment before its chord is settled
        double changeCost = 8.0;        // how much likelier a new chord must be, as a log probability, to be worth a change
        double seventhInBass = 1.5;     // how much likelier, as a log probability, a chord is than the network says when its seventh is in the bass
        int framesPerPass = 3;          // the network runs every this many frames: 3 is 3.6 times a second
        bool followTuning = true;
    };

    void prepare (double newRate, Network newNetwork, Settings newSettings)
    {
        // Nothing above 2.1 kHz is looked at, so a high rate is brought down to about 48 kHz first, by
        // averaging, which costs nothing that low
        averaged = std::max (1, (int) (newRate / 44100.0));
        rate = newRate / averaged;
        network = std::move (newNetwork);
        settings = newSettings;
        constantQ.prepare (rate);

        size_t size = 1;
        while (size < (size_t) ((numFrames + 4) * frameSeconds * rate) + 2 * (size_t) constantQ.getReach()) size <<= 1;
        history.assign (size, 0.0f);

        for (auto& e : estimators) e.prepare (rate);
        features.assign ((size_t) (numFrames * numBins), 0.0f);
        frameNumbers.assign ((size_t) numFrames, none);
        ordered.assign ((size_t) (numFrames * numBins), 0.0f);
        output.assign ((size_t) (numFrames * numChords), 0.0f);
        cameFrom.assign ((size_t) (numFrames * numChords), 0);
        reset();
    }

    void reset()
    {
        std::fill (history.begin(), history.end(), 0.0f);
        std::fill (frameNumbers.begin(), frameNumbers.end(), none);
        written = 0;
        sum = 0.0f;
        summed = 0;
        nextPassFrame = settings.framesPerPass;
        settledFrames = 0;
        settledChord = foundChord = noChord;
        settledBass = -1;
        thirds = {};
        lastRoot = -1;
        settledNoThird = false;
        thirdsBefore = {};
        keys.fill (-1);
        spellers.fill ({});
        settledChordFrame = 0;
        changes.clear();
        changes.push_back ({});
        restartTuning();
        if (std::abs (constantQ.getTuning()) > 0.0)
            constantQ.setTuning (0.0);
    }

    /** Mono audio, as it comes. Runs the network whenever it's due. */
    void push (const float* x, int numSamples)
    {
        if (averaged == 1)
            return pushAveraged (x, numSamples);

        std::array<float, 512> block;
        int n = 0;
        for (int i = 0; i < numSamples; ++i)
        {
            sum += x[i];
            if (++summed == averaged)
            {
                block[(size_t) n++] = sum / (float) averaged;
                sum = 0.0f;
                summed = 0;
            }
            if (n == (int) block.size() || (i == numSamples - 1 && n > 0))
            {
                pushAveraged (block.data(), n);
                n = 0;
            }
        }
    }

    /** May be changed as it runs. */
    void setLookahead (double seconds) noexcept    { settings.lookahead = seconds; }

    /** The changes so far, oldest first, or the last few thousand. The last still sounds at
        getSettledSeconds(). */
    const std::vector<Change>& getChanges() const noexcept   { return changes; }

    /** The chords are settled up to here. */
    double getSettledSeconds() const noexcept                { return (double) settledFrames * frameSeconds; }

    /** The recording's tuning as it's followed, in cents from A4 = 440 Hz. */
    double getTuning() const noexcept                        { return constantQ.getTuning(); }

private:
    static constexpr int64_t none = std::numeric_limits<int64_t>::min();
    static constexpr double tuningSpan = 20.0;          // seconds an estimator hears before it starts afresh
    static constexpr double minimumTuningSpan = 2.0, minimumConfidence = 0.4, tuningStep = 3.0;
    static constexpr double absent = 0.02;              // a third weaker than this isn't there
    static constexpr double silenceSeconds = 1.5;       // a gap between recordings, which may be tuned differently

    double rate = 48000.0;                              // after averaging
    int averaged = 1, summed = 0;
    float sum = 0.0f;
    Network network;
    Settings settings;
    ConstantQ constantQ;

    std::vector<float> history;                         // the last ten seconds and more, a power of two long
    int64_t written = 0, nextPassFrame = 0;

    std::vector<float> features;                        // a ring of frames, by frame number
    std::vector<int64_t> frameNumbers;                  // which frame is in each place, if it's finished
    std::vector<float> ordered, output;
    std::vector<int16_t> cameFrom;

    int64_t settledFrames = 0;
    int settledChord = noChord, settledBass = -1;
    int foundChord = noChord;                           // the settled chord as the network has it
    Thirds thirds;
    Thirds::Notes notes {};
    int lastRoot = -1, rootFrames = 0;                  // the settled chord's, and how long it's been that
    Played played;
    enum class Third { asFound, minor, none } third = Third::asFound;     // while it's that root
    bool settledNoThird = false;
    struct ThirdBefore { double total = 0.0, frames = 0.0; };
    std::array<ThirdBefore, 24> thirdsBefore {};         // by root, for those the network has as major, then minor
    int64_t settledChordFrame = 0;                      // where the settled chord began
    std::array<int, 12> keys {};                        // as shown each number of semitones down
    std::array<Speller, 12> spellers;
    std::array<int, numFrames> bass {};
    std::vector<Change> changes;

    // Two, half a span apart, so one always has at least half a span behind it
    std::array<PitchDsp::TuningEstimator, 2> estimators;
    std::array<int64_t, 2> heard {};
    int64_t silent = 0;
    bool tuningKnown = false;

    int64_t sampleOf (int64_t frame) const noexcept    { return (int64_t) std::llround ((double) frame * frameSeconds * rate); }

    void pushAveraged (const float* x, int numSamples)
    {
        while (numSamples > 0)
        {
            const int64_t due = sampleOf (nextPassFrame) - written;
            const int n = (int) std::clamp<int64_t> (due, 1, numSamples);
            append (x, n);
            x += n;
            numSamples -= n;

            if (written >= sampleOf (nextPassFrame))
            {
                updateTuning();
                pass (nextPassFrame);
                nextPassFrame += settings.framesPerPass;
            }
        }
    }

    void append (const float* x, int n)
    {
        const size_t mask = history.size() - 1;
        for (int i = 0; i < n; ++i)
        {
            history[(size_t) (written + i) & mask] = x[i];

            if (std::abs (x[i]) > 1.0e-4f)
                silent = 0;
            else if (++silent == (int64_t) (silenceSeconds * rate))
                restartTuning();
        }
        written += n;

        if (settings.followTuning)
            for (size_t e = 0; e < 2; ++e)
            {
                estimators[e].push (x, n);
                heard[e] += n;
            }
    }

    //==============================================================================
    void restartTuning()
    {
        for (auto& e : estimators) e.reset();
        heard = { 0, -(int64_t) (0.5 * tuningSpan * rate) };
        tuningKnown = false;
    }

    void updateTuning()
    {
        if (! settings.followTuning)
            return;

        for (size_t e = 0; e < 2; ++e)
            if (heard[e] >= (int64_t) (tuningSpan * rate))
            {
                estimators[e].reset();
                heard[e] = 0;
            }
            else if (heard[e] < 0 && heard[e] + (int64_t) (settings.framesPerPass * frameSeconds * rate) >= 0)
            {
                estimators[e].reset();     // the second starts half a span after the first
            }

        const size_t e = heard[0] >= heard[1] ? 0 : 1;
        if (heard[e] < (int64_t) (minimumTuningSpan * rate))
            return;

        const auto r = estimators[e].result();
        if (r.frames < 20 || r.confidence < minimumConfidence)
            return;

        // Half a semitone off could be read either way, which names every chord a semitone apart:
        // once it's been read one way, it stays that way
        double cents = r.cents;
        if (tuningKnown)
            cents += 100.0 * std::round ((constantQ.getTuning() - cents) / 100.0);
        if (std::abs (cents) > 70.0)
            cents = r.cents;

        tuningKnown = true;
        if (std::abs (cents - constantQ.getTuning()) >= tuningStep)
        {
            constantQ.setTuning (cents);
            std::fill (frameNumbers.begin(), frameNumbers.end(), none);
        }
    }

    //==============================================================================
    void pass (int64_t lastFrame)
    {
        const int64_t firstFrame = lastFrame - numFrames + 1;
        const int64_t upTo = lastFrame - (int64_t) std::llround (settings.lookahead / frameSeconds) + 1;
        const size_t mask = history.size() - 1;

        // Nothing but silence in the whole window, so there's nothing to work out
        if (silent > (int64_t) (numFrames * frameSeconds * rate) + 2 * constantQ.getReach())
        {
            if (upTo > settledFrames)
                settle (firstFrame, upTo, false);
            return;
        }

        for (int i = 0; i < numFrames; ++i)
        {
            const int64_t frame = firstFrame + i;
            const size_t place = (size_t) (((frame % numFrames) + numFrames) % numFrames);
            float* const f = features.data() + place * (size_t) numBins;

            if (frameNumbers[place] != frame)
            {
                const int64_t middle = sampleOf (frame);
                const int64_t oldest = std::max<int64_t> (0, written - (int64_t) history.size());
                constantQ.analyse ([&] (int offset)
                {
                    const int64_t at = middle + offset;
                    return at >= oldest && at < written ? history[(size_t) at & mask] : 0.0f;
                }, f);

                // One near the end hears more when the next pass comes, so it's done again then
                frameNumbers[place] = middle + constantQ.getReach() < written ? frame : none;
            }

            std::copy (f, f + numBins, ordered.begin() + (std::ptrdiff_t) i * numBins);
        }

        if (upTo <= settledFrames)
            return;

        const bool ran = network != nullptr && network (ordered.data(), output.data());
        settle (firstFrame, upTo, ran);
    }

    // The likeliest run of chords from the last settled to the newest frame, with each change at a
    // cost, of which only the part up to the lookahead is kept
    void settle (int64_t firstFrame, int64_t upTo, bool ran)
    {
        const int from = (int) std::max<int64_t> (0, settledFrames - firstFrame);
        const int to = (int) (upTo - firstFrame);
        std::array<int, numFrames> path;
        path.fill (noChord);

        if (ran)
        {
            // With its seventh in the bass, a chord's upper notes are another chord with the bass as one
            // of its notes, as Emaj7/D# holds G#m, and the network tends to hear that one. It has the
            // right one close behind, though, and nowhere near when it's really the other
            findBass (ordered.data(), bass);
            for (int i = from; i < numFrames; ++i)
                if (bass[(size_t) i] >= 0)
                    for (int c = 0; c < unknownChord; ++c)
                        if (const int seventh = seventhOf (c); seventh >= 0 && (rootOf (c) + seventh) % 12 == bass[(size_t) i])
                            output[(size_t) (i * numChords + c)] += (float) settings.seventhInBass;

            std::array<float, numChords> score, next;
            const float cost = (float) settings.changeCost;
            for (int c = 0; c < numChords; ++c)
                score[(size_t) c] = c == foundChord ? 0.0f : -cost;

            for (int i = from; i < numFrames; ++i)
            {
                const int best = (int) (std::max_element (score.begin(), score.end()) - score.begin());
                const float* const p = output.data() + i * numChords;
                for (int c = 0; c < numChords; ++c)
                {
                    const bool changed = score[(size_t) best] - cost > score[(size_t) c];
                    next[(size_t) c] = p[c] + (changed ? score[(size_t) best] - cost : score[(size_t) c]);
                    cameFrom[(size_t) (i * numChords + c)] = (int16_t) (changed ? best : c);
                }
                score = next;
            }

            int c = (int) (std::max_element (score.begin(), score.end()) - score.begin());
            for (int i = numFrames - 1; i >= from; --i)
            {
                path[(size_t) i] = c;
                c = cameFrom[(size_t) (i * numChords + c)];
            }
        }

        if (ran)
            Thirds::find (ordered.data(), notes);

        for (int i = from; i < to; ++i)
        {
            foundChord = path[(size_t) i];
            bool noThird = false;
            const int chord = ran ? withItsThird (path, i, firstFrame, noThird) : foundChord;
            const bool chordChanged = chord != settledChord || noThird != settledNoThird;
            if (chordChanged)
            {
                settledChord = chord;
                settledNoThird = noThird;
                settledChordFrame = firstFrame + i;
            }

            const int under = ran && isChord (settledChord) ? bassUnder (path, i, chordChanged ? -1 : settledBass, firstFrame + i - settledChordFrame) : -1;

            // A bass that's the third is one
            if (settledNoThird && under >= 0)
                if (const int above = (under - rootOf (settledChord) + 12) % 12; above == 3 || above == 4)
                {
                    settledNoThird = false;
                    third = above == 3 ? Third::minor : Third::asFound;
                    settledChord = rootOf (settledChord) * numQualities + (above == 3 ? minorTriad : majorTriad);
                }

            if (chordChanged || under != settledBass)
            {
                settledBass = under;
                changes.push_back ({ std::max (0.0, ((double) (firstFrame + i) - 0.5) * frameSeconds), settledChord, settledBass, {}, foundChord, settledNoThird });
                for (int down = 0; down < 12; ++down)
                {
                    auto& key = keys[(size_t) down];
                    if (isChord (settledChord))
                        key = findKey (changes, changes.back().start + 0.5, key, down);     // as if it's lasted a moment, so it counts
                    changes.back().tonics[(size_t) down] = (int8_t) spellers[(size_t) down].next (chordDown (settledChord, down), key, changes.back().start);
                }
            }
        }

        settledFrames = upTo;

        if (changes.size() > 8192)
            changes.erase (changes.begin(), changes.begin() + 4096);
    }

    // The chord at a frame, put right if its root's third is clearly minor in this song: from what's been
    // heard so far, and what's heard of this chord up to the newest frame. Near a change, the third may be
    // a note of the chord beside it
    int withItsThird (const std::array<int, numFrames>& path, int frame, int64_t firstFrame, bool& noThird)
    {
        thirds.fade();

        const int root = rootOf (path[(size_t) frame]);
        if (root < 0)
        {
            lastRoot = -1;
            return path[(size_t) frame];
        }

        constexpr int beside = 2;
        const auto isRoot = [&] (int i) { return i >= 0 && i < numFrames && rootOf (path[(size_t) i]) == root; };
        rootFrames = root == lastRoot ? rootFrames + 1 : 0;
        lastRoot = root;
        const auto isClear = [&] (int i) { return rootFrames + i - frame >= beside && isRoot (i + beside); };

        auto& song = thirds[root];
        if (isClear (frame))
            song.add (notes[(size_t) frame], output.data() + frame * numChords, root);

        auto all = song;
        for (int i = frame + 1; i < numFrames - 2 && isRoot (i); ++i)
            if (isClear (i))
                all.add (notes[(size_t) i], output.data() + i * numChords, root);

        const int chord = path[(size_t) frame];
        const bool isMajor = minorOf (chord) != chord, isMinor = qualityOf (chord) == minorTriad || qualityOf (chord) == minor7;
        if (isMajor && all.isMinor() && minorFits (changes, (double) (firstFrame + frame) * frameSeconds, root))
            return minorOf (chord);

        if (rootFrames == 0)
            third = thirdFrom (path, frame, root, all.wasTaken());

        if (isMajor && third == Third::minor)
            return minorOf (chord);

        noThird = third == Third::none && (isMajor || isMinor) && qualityOf (chord) != major6;
        return noThird ? root * numQualities + majorTriad : chord;
    }

    // Which third is played while a chord's root lasts, as far as it's been heard. Once for each, so its
    // name doesn't change as it's held
    Third thirdFrom (const std::array<int, numFrames>& path, int frame, int root, bool wasTakenForMinor)
    {
        const auto isRoot = [&] (int i) { return i < numFrames && rootOf (path[(size_t) i]) == root; };
        int count = 0;
        played.clear();
        for (int i = frame + 1; i < numFrames - 2 && count < 32 && isRoot (i + 1); ++i, ++count)
            played.add (ordered.data() + i * numBins);

        if (count < 3)
            return Third::asFound;

        const auto [minor, major] = played.thirdsOf (root);
        const bool isMajor = minorOf (path[(size_t) frame]) != path[(size_t) frame];

        // One that has had its third in this song most likely still does, if it can't be made out this time
        auto& before = thirdsBefore[(size_t) (isMajor ? root : root + 12)];
        const double now = isMajor ? major : minor;
        before.total = 0.8 * before.total + now * count;
        before.frames = 0.8 * before.frames + count;
        if (now > absent || before.total > absent * before.frames)
            return Third::asFound;

        return isMajor && minor > 0.1 && wasTakenForMinor ? Third::minor : Third::none;
    }

    // The bass to name with the chord at a frame, if it isn't the root: one that's held for the next
    // second, or as long as the chord lasts, so a bass that walks isn't named at every step
    int bassUnder (const std::array<int, numFrames>& path, int frame, int current, int64_t sinceChord) const
    {
        constexpr int held = 11, shortest = 4;
        const int root = rootOf (path[(size_t) frame]);
        std::array<int, 12> counts {};
        int sounding = 0, frames = 0;

        for (int i = frame; i < std::min (numFrames, frame + held) && path[(size_t) i] == path[(size_t) frame]; ++i, ++frames)
            if (bass[(size_t) i] >= 0)
            {
                ++counts[(size_t) bass[(size_t) i]];
                ++sounding;
            }

        // Too little left of the chord to tell
        if (frames < shortest || sounding < shortest)
            return current;

        const int most = (int) (std::max_element (counts.begin(), counts.end()) - counts.begin());
        if (counts[(size_t) most] < 0.8 * sounding)
            return current;

        // A root and fifth taken in turn is just the chord, so a fifth counts only from the chord's
        // start; and a tritone or a semitone above the root is likelier misheard
        const int interval = (most - root + 12) % 12;
        if (interval == 0 || interval == 1 || interval == 6 || (interval == 7 && most != current && sinceChord > 2))
            return -1;

        return most;
    }
};

//==============================================================================
/** The chords as a row that moves along as they're heard, one of them in front at a time. Each comes to
    the front a little before it starts, so there's time to get to it. */
struct Row
{
    struct Item
    {
        int chord = noChord, bass = -1;
        std::array<int8_t, 12> tonics {};
        double start = 0.0, end = 0.0;          // seconds; the end's infinite if it isn't known yet
        double leaves = 0.0, arrives = 0.0;     // when it sets off for the front, and gets there
        bool noThird = false;
    };

    static constexpr double early = 0.3, travel = 0.25, shortest = 0.2;

    std::vector<Item> items;                    // oldest first

    Row (const std::vector<Change>& changes, double settled)
    {
        constexpr double forever = std::numeric_limits<double>::infinity();

        for (size_t i = 0; i < changes.size(); ++i)
        {
            const auto& c = changes[i];
            const double end = i + 1 < changes.size() ? changes[i + 1].start : forever;
            if (! isChord (c.chord))
                continue;

            // One that's over in a flash can't be played, and may well be a mistake: the one before
            // stays instead. The newest waits until it's known not to be
            if (std::min (end, settled) - c.start < shortest)
            {
                if (! items.empty() && i + 1 < changes.size() && c.start - items.back().end < 1.0e-6)
                    items.back().end = end;
                continue;
            }

            // The same again after a moment's nothing is the same one
            if (! items.empty() && items.back().chord == c.chord && items.back().bass == c.bass && items.back().noThird == c.noThird && c.start - items.back().end < 0.5)
            {
                items.back().end = end;
                continue;
            }

            // Sooner after a short one, so that has its time in front too
            const double since = items.empty() ? forever : c.start - items.back().start;
            Item item { c.chord, c.bass, c.tonics, c.start, end, 0.0, c.start - std::min (early, 0.35 * since) };
            item.noThird = c.noThird;
            item.leaves = item.arrives - std::min (travel, 0.25 * since);
            items.push_back (item);
        }
    }

    /** The index of the one in front, and part way to the next's while that's on its way; -1 if none
        has set off yet. */
    double frontAt (double now) const noexcept
    {
        double front = -1.0;
        for (const auto& item : items)
        {
            const double t = std::clamp ((now - item.leaves) / std::max (1.0e-3, item.arrives - item.leaves), 0.0, 1.0);
            front += t * t * (3.0 - 2.0 * t);
        }
        return front;
    }
};
} // namespace ChordDsp
