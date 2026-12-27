// Checks the chord detection's signal processing (Source/Plugins/ChordDsp.h), with no network: the
// constant-Q transform against librosa's, which the network was trained on, at every sample rate; its
// correction for a recording's tuning; the chords' names; and, with a stand-in network, the detector's
// timing, lookahead, smoothing, tuning and reset, and the cost.
// Build and run: tests/chord-dsp/run.sh

#include "../../Source/Plugins/ChordDsp.h"
#include "cqt_reference.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

using namespace ChordDsp;

namespace
{
int failures = 0;

void checkRange (const std::string& name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-66s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name.c_str(), actual, low, high);
    failures += ok ? 0 : 1;
}

void check (const std::string& name, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name.c_str());
    failures += ok ? 0 : 1;
}

// Must match make_reference.py
double signal (double t, double ratio = 1.0)
{
    static const double parts[][4] { { 41.2, .3, 0, .2 }, { 110, .25, 1, .3 }, { 164.81, .2, 2, .1 }, { 277.18, .15, 3, .5 },
                                     { 440, .2, 4, 0 }, { 659.26, .1, 5, .4 }, { 987.77, .08, 6, .2 }, { 1760, .05, 7, 0 } };
    double sum = 0.0;
    for (const auto& p : parts) sum += p[1] * std::sin (2.0 * pi * p[0] * ratio * t + p[2]) * std::exp (-t * p[3]);
    return sum;
}

std::vector<float> transform (double rate, int frame, double cents, double ratio = 1.0)
{
    ConstantQ q;
    q.prepare (rate);
    q.setTuning (cents);
    std::vector<float> out ((size_t) numBins);
    const auto middle = std::llround (frame * frameSeconds * rate);
    q.analyse ([&] (int i) { const auto at = middle + i; return at < 0 ? 0.0 : signal ((double) at / rate, ratio); }, out.data());
    return out;
}

void testConstantQ()
{
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        // In the network's own log magnitudes, where it matters: within 40 dB of the loudest
        double worst = 0.0;
        for (int f = 0; f < 4; ++f)
        {
            const auto ours = transform (rate, referenceFrames[f], 0.0);
            const double loudest = *std::max_element (reference[f], reference[f] + numBins);
            for (int b = 0; b < numBins; ++b)
                if (reference[f][b] > loudest * 0.01)
                    worst = std::max (worst, std::abs (ours[(size_t) b] - std::log (reference[f][b])));
        }
        checkRange ("furthest from librosa at " + std::to_string ((int) rate) + " Hz, in log magnitude", worst, 0.0, 0.1);
    }

    const auto straight = transform (48000.0, 20, 0.0);
    for (double cents : { -50.0, -20.0, 35.0 })
    {
        const auto detuned = transform (48000.0, 20, cents, std::exp2 (cents / 1200.0));
        double worst = 0.0;
        for (int b = 0; b < numBins; ++b)
            if (straight[(size_t) b] > *std::max_element (straight.begin(), straight.end()) - 4.0f)
                worst = std::max (worst, (double) std::abs (detuned[(size_t) b] - straight[(size_t) b]));
        checkRange ("corrected for " + std::to_string ((int) cents) + " cents, furthest from in tune", worst, 0.0, 0.1);
    }
}

void testNames()
{
    check ("C is 1", chordName (1) == "C" && chordLabel (1) == "C:maj");
    check ("F#m7", chordName (6 * 14 + minor7) == "F#m7" && chordLabel (6 * 14 + minor7) == "F#:min7");
    check ("with a bass", chordName (4 * 14 + major7, 3) == "Emaj7/D#"
                              && chordLabel (4 * 14 + major7, 3) == "E:maj7/7" && chordLabel (9 * 14 + minorTriad, 7) == "A:min/b7");
    check ("none and unknown", chordName (noChord).empty() && chordName (unknownChord) == "?" && chordLabel (noChord) == "N" && chordLabel (unknownChord) == "X");

    const auto inKey = [] (int key) { std::string s; for (int r = 0; r < 12; ++r) s += chordName (r * 14 + majorTriad, -1, fifthsOf (key)) + " "; return s; };
    check ("roots in C",  inKey (0) == "C Db D Eb E F F# G Ab A Bb B ");
    check ("roots in E",  inKey (4) == "C C# D D# E F F# G G# A A# B ");
    check ("roots in Eb", inKey (3) == "C Db D Eb E F Gb G Ab A Bb B ");
    check ("roots in Db", inKey (1) == "C Db D Eb E F Gb G Ab A Bb B ");
    check ("the bass goes with its chord", chordName (4 * 14 + majorTriad, 8, 0) == "E/G#" && chordName (0 * 14 + minorTriad, 3, -3) == "Cm/Eb"
                                               && chordName (8 * 14 + majorTriad, 0, -3) == "Ab/C" && chordName (6 * 14 + majorTriad, 10, 5) == "F#/A#");
    check ("a leading diminished", chordName (8 * 14 + diminished7, -1, 0) == "G#dim7" && chordName (11 * 14 + halfDiminished7, -1, 0) == "Bm7b5");
    check ("always in sharps", chordName (10 * 14 + minor7, 3, -5, Accidentals::sharps) == "A#m7/D#" && chordName (5 * 14, 0, -5, Accidentals::sharps) == "Fm/C");
    check ("always in flats", chordName (4 * 14 + majorTriad, 8, 4, Accidentals::flats) == "E/Ab" && chordName (6 * 14 + diminished, -1, 4, Accidentals::flats) == "Gbdim"
                                  && chordName (11 * 14 + majorTriad, -1, 4, Accidentals::flats) == "B");
    check ("down two", chordDown (0 * 14 + major7, 2) == 10 * 14 + major7 && chordDown (4 * 14, -1) == 5 * 14 && noteDown (1, 2) == 11
                           && noteDown (-1, 2) == -1 && chordDown (noChord, 2) == noChord);
}

// Chords two seconds apart
std::vector<Detector::Change> everyTwo (const std::vector<int>& chords)
{
    std::vector<Detector::Change> changes;
    for (const int c : chords) changes.push_back ({ 2.0 * (double) changes.size(), c, -1 });
    return changes;
}

void testKey()
{
    const auto maj = [] (int root) { return root * 14 + majorTriad; };
    const auto min = [] (int root) { return root * 14 + minorTriad; };
    const auto dom = [] (int root) { return root * 14 + dominant7; };
    const auto key = [] (const std::vector<int>& chords, int current = -1) { return findKey (everyTwo (chords), 2.0 * (double) chords.size(), current); };

    check ("none yet", key ({}) == -1 && key ({ noChord }) == -1 && key ({ noChord }, 5) == 5);
    check ("C, Am, F, G is C", key ({ maj (0), min (9), maj (5), maj (7) }) == 0);
    check ("Cm, Ab, Eb, Bb is Eb", key ({ min (0), maj (8), maj (3), maj (10) }) == 3);
    check ("E, C#m, A, B is E", key ({ maj (4), min (1), maj (9), maj (11) }) == 4);
    check ("Am, Dm, E7 is still C", key ({ min (9), min (2), dom (4), min (9) }) == 0);
    check ("one odd chord doesn't change it", key ({ maj (0), min (9), maj (5), maj (7), maj (0), maj (10) }, 0) == 0);

    std::vector<int> modulated (30, maj (0));
    for (int i = 0; i < 20; ++i) { modulated.push_back (maj (4)); modulated.push_back (maj (11)); }
    check ("a new key is followed", fifthsOf (key (modulated, 0)) >= 3);
}

// The names a song's roots are given, in the order they come, each once
std::string rootsNamed (const std::vector<int>& chords, int down = 0)
{
    Speller speller;
    std::vector<Change> changes;
    std::string names = " ";
    int key = -1;
    for (const int chord : chords)
    {
        changes.push_back ({ 2.0 * (double) changes.size(), chord, -1 });
        key = findKey (changes, changes.back().start + 0.5, key, down);
        const int tonic = speller.next (chordDown (chord, down), key, changes.back().start);
        const auto name = chordName (rootOf (chordDown (chord, down)) * 14 + majorTriad, -1, tonic) + " ";
        if (names.find (" " + name) == std::string::npos) names += name;
    }
    return names;
}

void testSpelling()
{
    using Chords = std::vector<int>;
    const auto maj = [] (int root) { return root * 14 + majorTriad; };
    const auto min = [] (int root) { return root * 14 + minorTriad; };
    const auto song = [] (const Chords& verse, const Chords& chorus)
    {
        Chords all;
        for (const int part : { 0, 0, 1, 1, 0, 0, 1, 1, 1, 0 })
            for (int i = 0; i < 2; ++i) all.insert (all.end(), (part == 0 ? verse : chorus).begin(), (part == 0 ? verse : chorus).end());
        return all;
    };

    const auto ebMinor = song ({ min (3), maj (11), maj (6), maj (1) }, { min (8), maj (1), min (3), maj (10) });
    check ("Eb minor stays in flats", rootsNamed (ebMinor) == " Eb B Gb Db Ab Bb ");
    check ("F# stays in sharps", rootsNamed (song ({ maj (6), maj (1), min (3), maj (11) }, { min (8), maj (11), maj (6), maj (1) })) == " F# C# D# B G# ");
    check ("B from its fifth is in sharps", rootsNamed (song ({ maj (6), maj (11), maj (4) }, { min (1), min (8), maj (6) })) == " F# B E C# G# ");
    check ("Db is in flats", rootsNamed (song ({ maj (1), maj (11), maj (6) }, { maj (1), maj (8), maj (6) })) == " Db B Gb Ab ");

    // Every progression of four chords of a key, and another for the chorus, at every fret of a capo
    const Chords scale { maj (0), min (2), min (4), maj (5), maj (7), min (9), maj (10), maj (3), maj (8) };
    std::mt19937 random (5);
    int twice = 0;
    for (int i = 0; i < 3000; ++i)
    {
        Chords verse, chorus;
        const int up = (int) (random() % 12);
        for (int c = 0; c < 4; ++c)
        {
            verse.push_back (chordDown (scale[random() % 6], -up));
            chorus.push_back (chordDown (scale[random() % scale.size()], -up));
        }
        const auto all = song (verse, chorus);
        std::array<bool, 12> used {};
        for (const int c : all) used[(size_t) rootOf (c)] = true;
        const auto names = rootsNamed (all, i % 12);
        twice += std::count (names.begin(), names.end(), ' ') - 1 != std::count (used.begin(), used.end(), true);
    }
    checkRange ("songs of 3000 with a chord named both ways", twice, 0.0, 60.0);

    Chords changed;
    for (int i = 0; i < 12; ++i) changed.insert (changed.end(), { maj (8), maj (1), maj (3) });
    for (int i = 0; i < 30; ++i) changed.insert (changed.end(), { maj (4), maj (9), maj (11), min (1), min (8) });
    const auto after = rootsNamed (changed);
    check ("a new key far off is named its own way", after.find (" C# ") != std::string::npos && after.find (" G# ") != std::string::npos);
}

void testRow()
{
    Row row ({ { 0.0, noChord, -1 }, { 1.0, 1, -1 }, { 5.0, noChord, -1 }, { 5.3, 1, -1 }, { 7.0, 15, -1 }, { 7.4, 29, -1 }, { 9.0, noChord, -1 } }, 9.5);
    check ("a moment's nothing joined up", row.items.size() == 3 && std::abs (row.items[0].end - 7.0) < 1e-9 && std::abs (row.items[2].end - 9.0) < 1e-9);
    check ("nothing in front at first", std::abs (row.frontAt (0.0) + 1.0) < 1e-9);
    check ("in front before it starts", std::abs (row.frontAt (6.71) - 1.0) < 1e-9 && std::abs (row.frontAt (6.44)) < 1e-9);
    check ("a short one has its time", std::abs (row.frontAt (7.15) - 1.0) < 1e-9 && std::abs (row.frontAt (7.4) - 2.0) < 1e-9);

    const std::vector<Change> flash { { 0.0, 1, -1 }, { 4.0, 15, -1 }, { 4.1, 29, -1 } };
    check ("one that may be a flash waits", Row ({ flash.begin(), flash.end() - 1 }, 4.1).items.size() == 1 && Row ({ flash.begin(), flash.end() - 1 }, 4.3).items.size() == 2);
    const Row without (flash, 5.0);
    check ("and is left out if it was", without.items.size() == 2 && without.items[1].chord == 29 && std::abs (without.items[0].end - 4.1) < 1e-9);

    bool forwards = true;
    for (double t = 0.0, last = -1.0; t < 10.0; t += 0.01) { const double f = row.frontAt (t); forwards = forwards && f >= last - 1e-9; last = f; }
    check ("only moves forwards", forwards);
    check ("empty", std::abs (Row ({}, 0.0).frontAt (3.0) + 1.0) < 1e-9);
}

//==============================================================================
// Stands in for the network: a major chord on the loudest pitch class, or none in silence
bool loudestNote (const float* features, float* out)
{
    for (int f = 0; f < numFrames; ++f)
    {
        std::array<double, 12> notes {};
        for (int b = 0; b < numBins; b += 2) notes[(size_t) (b / 2 % 12)] += std::exp (features[f * numBins + b]);
        const auto top = std::max_element (notes.begin(), notes.end());
        const int chord = *top < 1.0e-3 ? noChord : (int) (top - notes.begin()) * 14 + majorTriad;
        for (int c = 0; c < numChords; ++c) out[f * numChords + c] = c == chord ? -0.05f : -6.0f;
    }
    return true;
}

struct Run { std::vector<Detector::Change> changes; double settled = 0.0, tuning = 0.0; };

// A note every two seconds, with harmonics
Run play (double rate, double cents, int block, Detector::Settings settings, Detector::Network network = loudestNote)
{
    static const int semitones[] { 0, 5, 7, 9, 2 };
    std::vector<float> x ((size_t) (10.0 * rate));
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / rate, hz = 261.6256 * std::exp2 (semitones[std::min (4, (int) (t / 2.0))] / 12.0 + cents / 1200.0);
        for (int h = 1; h <= 4; ++h) x[i] += (float) (0.2 / (h * h) * std::sin (2.0 * pi * hz * h * t));
    }

    Detector d;
    d.prepare (rate, network, settings);
    for (size_t at = 0; at < x.size(); at += (size_t) block)
        d.push (x.data() + at, (int) std::min (x.size() - at, (size_t) block));
    return { d.getChanges(), d.getSettledSeconds(), d.getTuning() };
}

void checkMelody (const std::string& name, const Run& r)
{
    static const char* const expected[] { "C", "F", "G", "A", "D" };
    std::vector<Detector::Change> chords;
    for (const auto& c : r.changes) if (c.chord != noChord) chords.push_back (c);

    bool right = chords.size() >= 4;
    double late = 0.0;
    for (size_t i = 0; i < chords.size() && i < 5; ++i)
    {
        right = right && chordName (chords[i].chord) == expected[i];
        if (i > 0) late = std::max (late, std::abs (chords[i].start - 2.0 * (double) i));
    }
    check (name + ": the right chords, and no others", right && chords.size() <= 5);
    checkRange (name + ": furthest change from its time, s", late, 0.0, 0.12);
}

void testDetector()
{
    Detector::Settings settings;
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        checkMelody (std::to_string ((int) rate) + " Hz", play (rate, 0.0, 512, settings));

    const auto a = play (48000.0, 0.0, 512, settings), b = play (48000.0, 0.0, 7001, settings);
    bool same = a.changes.size() == b.changes.size();
    for (size_t i = 0; same && i < a.changes.size(); ++i) same = a.changes[i].chord == b.changes[i].chord && a.changes[i].start == b.changes[i].start;
    check ("the same whatever the block size", same);

    checkRange ("settled this long after it's heard, s", 10.0 - a.settled, settings.lookahead - 0.1, settings.lookahead + 0.4);
    auto quick = settings;
    quick.lookahead = 1.0;
    checkRange ("the same with a lookahead of 1 s", 10.0 - play (48000.0, 0.0, 512, quick).settled, 0.9, 1.4);

    for (double cents : { -40.0, 30.0 })
    {
        const auto r = play (48000.0, cents, 512, settings);
        checkMelody (std::to_string ((int) cents) + " cents off", r);
        checkRange ("the tuning it finds, cents", r.tuning, cents - 4.0, cents + 4.0);
    }

    auto fixed = settings;
    fixed.followTuning = false;
    checkRange ("not followed when told not to", play (48000.0, 30.0, 512, fixed).tuning, 0.0, 0.0);

    // One stray frame in the network's answers isn't a chord change
    int pass = 0;
    const auto r = play (48000.0, 0.0, 512, settings, [&pass] (const float* in, float* out)
    {
        loudestNote (in, out);
        const int f = 60 + pass++ % 20;
        for (int c = 0; c < numChords; ++c) out[f * numChords + c] = c == 3 ? -0.5f : c == 1 ? -1.5f : -2.0f;
        return true;
    });
    checkMelody ("a stray frame", r);

    const auto failed = play (48000.0, 0.0, 512, settings, [] (const float*, float*) { return false; });
    check ("no chords if the network fails", failed.changes.size() == 1 && failed.changes[0].chord == noChord);

    // Long silence: the network's left alone, and it picks up again after
    {
        int passes = 0;
        Detector quiet;
        quiet.prepare (48000.0, [&passes] (const float* in, float* out) { ++passes; return loudestNote (in, out); }, settings);
        std::vector<float> silence (48000 * 30), note (48000 * 5);
        for (size_t i = 0; i < note.size(); ++i) note[i] = 0.3f * (float) std::sin (2.0 * pi * 261.6256 * (double) i / 48000.0);
        quiet.push (note.data(), (int) note.size());
        quiet.push (silence.data(), (int) silence.size());
        const int before = passes;
        quiet.push (silence.data(), (int) silence.size());
        const bool idle = passes == before && quiet.getChanges().back().chord == noChord;
        quiet.push (note.data(), (int) note.size());
        check ("rests in silence", idle);
        // The stand-in hears the first trace of a note, half a second before the note itself: a frame is a second long
        check ("and picks up after it", chordName (quiet.getChanges().back().chord) == "C"
                                            && std::abs (quiet.getChanges().back().start - 65.0) < 0.6 && quiet.getSettledSeconds() > 67.0);
    }

    Detector d;
    d.prepare (48000.0, loudestNote, settings);
    std::vector<float> tone (48000 * 5);
    for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.3f * (float) std::sin (2.0 * pi * 261.6256 * std::exp2 (0.025) * (double) i / 48000.0);
    d.push (tone.data(), (int) tone.size());
    const bool hadChord = d.getChanges().size() > 1;
    d.reset();
    check ("reset forgets it all", hadChord && d.getChanges().size() == 1 && d.getSettledSeconds() == 0.0 && d.getTuning() == 0.0);
}

//==============================================================================
// A bass line, a note every `each` seconds, under a network that always hears the same: G#m, with Emaj7
// this far behind it
std::vector<Detector::Change> playBass (const std::vector<double>& line, double each, float behind, int first = 8 * 14 + minorTriad)
{
    Detector d;
    d.prepare (48000.0, [=] (const float*, float* out)
    {
        for (int f = 0; f < numFrames; ++f)
            for (int c = 0; c < numChords; ++c)
                out[f * numChords + c] = c == first ? -0.6f : c == 4 * 14 + major7 ? -0.6f - behind : -12.0f;
        return true;
    }, {});

    std::vector<float> x ((size_t) (48000.0 * each * (double) line.size()));
    double phase = 0.0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        phase += 2.0 * pi * line[(size_t) ((double) i / 48000.0 / each)] / 48000.0;
        x[i] = (float) (0.4 * std::sin (phase) + 0.15 * std::sin (2.0 * phase) + 0.1 * std::sin (2.0 * pi * 415.305 * (double) i / 48000.0));
    }
    d.push (x.data(), (int) x.size());

    auto changes = d.getChanges();
    while (changes.size() > 1 && (changes[0].chord == noChord || changes[1].start < 0.3))    // as the bass is first made out
        changes.erase (changes.begin());
    return changes;
}

// As the network has them: bare tones have no thirds
std::string written (const std::vector<Detector::Change>& changes)
{
    std::string text;
    for (const auto& c : changes) text += (text.empty() ? "" : " ") + chordName (c.found, c.bass);
    return text;
}

void testBass()
{
    constexpr double b = 61.7354, e = 82.4069, dSharp = 77.7817, gSharp = 51.9131;
    const auto is = [] (const char* name, const std::vector<Detector::Change>& got, const std::string& want)
    {
        check (std::string (name) + ": " + written (got), written (got) == want);
    };
    is ("Emaj7 just behind G#m, with its seventh in the bass", playBass ({ dSharp, dSharp }, 4.0, 0.7f), "Emaj7/D#");
    is ("far behind it, so left alone", playBass ({ dSharp, dSharp }, 4.0, 6.0f), "G#m/D#");
    is ("just behind it, with G# in the bass", playBass ({ gSharp, gSharp }, 4.0, 0.7f), "G#m");

    constexpr int eMajor = 4 * 14 + majorTriad;
    is ("root and fifth in turn aren't named", playBass ({ e, b, e, b, e, b }, 1.2, 8.0f, eMajor), "E");
    is ("nor a bass that walks", playBass ({ e, gSharp, b, gSharp, e, gSharp, b, gSharp, e, gSharp, b, gSharp, e, gSharp, b, gSharp }, 0.5, 8.0f, eMajor), "E");

    const auto falls = playBass ({ e, dSharp }, 4.0, 8.0f, eMajor);
    is ("a bass that moves under a held chord is", falls, "E E/D#");
    checkRange ("when it's shown to move, s", falls.back().start, 3.7, 4.3);
}

// Four seconds each of E with no third, a B minor and an A minor, then E, B minor and E again. The network has E down as
// major each time, but for a moment as the riff ends, if it's in doubt; the first time, from 2 s, the notes
// given sound over it a second or so
std::string playRiff (const std::vector<double>& over, int second = 11 * 14 + minorTriad, int third = 9 * 14 + minorTriad, bool doubt = true)
{
    constexpr double rate = 48000.0;
    const std::array<int, 6> chords { 4 * 14 + majorTriad, second, third, 4 * 14 + majorTriad, second, 4 * 14 + majorTriad };
    std::vector<float> x ((size_t) (24.0 * rate));
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double s = (double) i / rate;
        const int root = rootOf (chords[(size_t) (s / 4.0)]);
        double v = std::sin (2.0 * pi * 65.4064 * std::exp2 (root / 12.0) * s);
        if (root != 4)
            for (const int up : { qualityOf (chords[(size_t) (s / 4.0)]) == minorTriad ? 15 : 16, 19 })
                v += 0.4 * std::sin (2.0 * pi * 65.4064 * std::exp2 ((root + up) / 12.0) * s);
        if (s > 1.8 && s < 3.0)
            for (const double hz : over) v += 0.8 * std::sin (2.0 * pi * hz * s);
        x[i] = (float) (0.2 * v);
    }

    // It's told which chord it is by the root, the loudest low note
    Detector d;
    int pass = 0;
    d.prepare (rate, [&] (const float* in, float* out)
    {
        for (int f = 0; f < numFrames; ++f)
        {
            const float* const row = in + f * numBins;
            const auto top = std::max_element (row + 23, row + 47);
            const int root = *top < -7.0f ? -1 : (int) (top - row + 1) / 2 % 12;
            int chord = noChord;
            for (const int c : chords) if (rootOf (c) == root) chord = c;
            for (int c = 0; c < numChords; ++c) out[f * numChords + c] = c == chord ? -0.05f : -6.0f;

            // From 2.6 to 3.4 s: too little for a change of chord. It's first run at frame 24, past the lookahead
            if (const double at = (24 + pass * 3 - numFrames + 1 + f) * frameSeconds; doubt && at > 2.6 && at < 3.4)
                out[f * numChords + 4 * 14 + minorTriad] = 0.05f;
        }
        ++pass;
        return true;
    }, {});
    d.push (x.data(), (int) x.size());

    // Without what's settled of the first chord, before the riff's been heard
    std::string names;
    for (const auto& c : d.getChanges()) if (c.start > 2.0 && isChord (c.chord)) names += (names.empty() ? "" : " ") + chordName (c.chord, -1, keyOfSharps, Accidentals::fromKey, c.noThird);
    return names;
}

void testThirds()
{
    const auto is = [] (const std::string& name, const std::string& got, const std::string& right) { check (name + ": " + got, got == right); };
    constexpr double g = 97.9989, gSharp = 103.8262;

    is ("no third heard", playRiff ({}), "Bm Am E5 Bm E5");
    is ("a G heard over E, so it's minor, and stays so", playRiff ({ g }), "Bm Am Em Bm Em");
    is ("but not if the network never takes it for minor", playRiff ({ g }, 11 * 14 + minorTriad, 9 * 14 + minorTriad, false), "Bm Am E5 Bm E5");
    is ("a G# too, so it isn't minor", playRiff ({ g, gSharp }), "Bm Am E5 Bm E5");
    is ("a G higher up is a riff", playRiff ({ 4.0 * g }), "Bm Am E5 Bm E5");
    is ("a G that doesn't fit the other chords", playRiff ({ g }, 11 * 14 + majorTriad, 1 * 14 + minorTriad), "B C#m E5 B E5");
    check ("a fifth's name", chordName (10 * 14 + majorTriad, -1, -3, Accidentals::fromKey, true) == "Bb5" && chordLabel (4 * 14 + majorTriad, -1, true) == "E:5");

    // A low E, its overtones fading as a string's do, alone, then with each third
    ConstantQ q;
    q.prepare (48000.0);
    const auto thirds = [&q] (double also)
    {
        std::array<float, numBins> row;
        q.analyse ([also] (int i)
        {
            double v = 0.0;
            for (int h = 1; h <= 12; ++h)
                v += std::pow (0.7, h) * (std::sin (2.0 * pi * 82.4069 * h * i / 48000.0) + (also > 0.0 ? 0.6 * std::sin (2.0 * pi * also * h * i / 48000.0) : 0.0));
            return (float) (0.1 * v);
        }, row.data());
        Played played;
        played.clear();
        played.add (row.data());
        return played.thirdsOf (4);
    };
    const auto none = thirds (0.0), minor = thirds (2.0 * g), major = thirds (2.0 * gSharp);
    checkRange ("a low note's overtones aren't a major third", none.major, 0.0, 0.02);
    checkRange ("nor a minor one", none.minor, 0.0, 0.02);
    checkRange ("a major third played is", major.major, 0.2, 1.0);
    checkRange ("and a minor one", minor.minor, 0.2, 1.0);

    check ("the minor of each", minorOf (4 * 14 + dominant7) == 4 * 14 + minor7 && minorOf (4 * 14 + major7) == 4 * 14 + major7 && minorOf (noChord) == noChord);
}

void testCost()
{
    for (double rate : { 48000.0, 192000.0 })
    {
        Detector d;
        d.prepare (rate, loudestNote, {});
        std::vector<float> x ((size_t) rate * 10);
        for (size_t i = 0; i < x.size(); ++i) x[i] = (float) signal (std::fmod ((double) i / rate, 4.0), 1.0);
        const auto start = std::chrono::steady_clock::now();
        d.push (x.data(), (int) x.size());
        const double percent = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count() * 10.0;
        const std::string name = "cost at " + std::to_string ((int) rate) + " Hz without the network, % of one core";
        if (std::getenv ("CI") != nullptr) std::printf ("     %s %.2f (not checked on CI)\n", name.c_str(), percent);
        else checkRange (name, percent, 0.0, 12.0);
    }
}
} // namespace

int main (int argc, char**)
{
    // The cost is timed in a build of its own, without the sanitizers
    if (argc > 1)
    {
        testCost();
        return failures == 0 ? 0 : 1;
    }

    testConstantQ();
    testNames();
    testKey();
    testSpelling();
    testRow();
    testDetector();
    testThirds();
    testBass();
    std::printf (failures == 0 ? "All passed\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
