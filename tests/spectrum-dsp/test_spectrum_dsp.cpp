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
/*  The spectrum analysis shared by the Meter and the Parametric EQ's graph (SpectrumDsp.h): a sine
    reads its level at its frequency at any sample rate, the FFT grows with the rate so its bins
    stay as many Hz wide, the FIFO passes samples and drops them when full, samples from before a
    change of rate are never analysed with those after it, and a writer and reader on two threads
    share nothing they shouldn't.
*/
#include "../../Source/Plugins/SpectrumDsp.h"

#include <cstdio>
#include <limits>
#include <thread>

using SpectrumDsp::Analyser;
using SpectrumDsp::Fifo;

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static void checkNear (const char* what, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%s %-66s %9.3f (expected %.3f to %.3f)\n", ok ? "  ok  " : "FAILED", what, actual, low, high);
    failures += ok ? 0 : 1;
}

static constexpr double pi = 3.14159265358979323846;

// Pushes a sine of the given amplitude, in blocks, as the audio thread would
static void pushSine (Fifo& fifo, double rate, double hz, float amplitude, int numSamples, int& phase)
{
    float block[256];

    for (int done = 0; done < numSamples; done += 256)
    {
        const auto n = std::min (256, numSamples - done);

        for (int i = 0; i < n; ++i)
            block[i] = amplitude * (float) std::sin (2.0 * pi * hz * (phase++) / rate);

        fifo.push (block, block, n, rate);
    }
}

// The level at a frequency, straight from the analysis (not eased)
static float levelAt (Analyser& a, double hz)
{
    a.analyse();

    // Eased to the target in one step, by updating many times with nothing new
    for (int i = 0; i < 400; ++i)
        a.update (false, true);

    return a.levelBetween (hz / 1.01, hz * 1.01, Analyser::combined);
}

static void testOrders()
{
    check ("44.1 and 48 kHz: 4096 points", Analyser::orderFor (44100.0) == 12 && Analyser::orderFor (48000.0) == 12);
    check ("88.2 and 96 kHz: 8192", Analyser::orderFor (88200.0) == 13 && Analyser::orderFor (96000.0) == 13);
    check ("176.4 and 192 kHz: 16384", Analyser::orderFor (176400.0) == 14 && Analyser::orderFor (192000.0) == 14);
    check ("352.8 and 384 kHz: 32768", Analyser::orderFor (352800.0) == 15 && Analyser::orderFor (384000.0) == 15);
    check ("22.05 and 32 kHz: 2048", Analyser::orderFor (22050.0) == 11 && Analyser::orderFor (32000.0) == 11);
    check ("no rate yet: as at 48 kHz", Analyser::orderFor (0.0) == 12);

    Analyser a;

    for (const auto rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0, 384000.0 })
    {
        a.prepare (rate);
        char what[96];
        std::snprintf (what, sizeof what, "at %.1f kHz, bins about 11 Hz wide", rate / 1000.0);
        checkNear (what, a.binHz(), 10.7, 11.8);
    }
}

// A sine at 0 dBFS reads 0 dB at its frequency, at every rate, through the FIFO
static void testCalibration()
{
    for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        for (const auto hz : { 100.0, 1000.0, 10000.0 })
        {
            Fifo fifo;
            Analyser a;
            int phase = 0;

            // The first push starts a run, which the first read drops: what's pushed after counts
            pushSine (fifo, rate, hz, 1.0f, 16, phase);
            a.read (fifo);
            pushSine (fifo, rate, hz, 1.0f, a.getFftSize() * 2, phase);
            a.read (fifo);

            char what[96];
            std::snprintf (what, sizeof what, "at %.1f kHz, a 0 dBFS sine at %.0f Hz reads 0 dB", rate / 1000.0, hz);
            checkNear (what, levelAt (a, hz), -1.0, 0.3);
        }
    }

    // And quieter ones as quieter, by as much
    Fifo fifo;
    Analyser a;
    int phase = 0;
    pushSine (fifo, 48000.0, 1000.0, 0.1f, 16, phase);
    a.read (fifo);
    pushSine (fifo, 48000.0, 1000.0, 0.1f, 8192, phase);
    a.read (fifo);
    checkNear ("a sine at -20 dBFS reads -20 dB", levelAt (a, 1000.0), -21.0, -19.7);
    checkNear ("and far from it, much lower", levelAt (a, 8000.0), -200.0, -70.0);
}

static void testFifo()
{
    Fifo fifo;
    std::vector<float> l (1000), r (1000), outL (1000), outR (1000);

    for (int i = 0; i < 1000; ++i)
    {
        l[(size_t) i] = (float) i;
        r[(size_t) i] = (float) -i;
    }

    fifo.push (l.data(), r.data(), 1000, 48000.0);
    check ("a push starts a run, at its rate", fifo.getRun() == 1 && fifo.getSampleRate() == 48000.0);

    const auto got = fifo.pop (outL.data(), outR.data(), 1000);
    check ("what's pushed pops, in order, each channel its own", got == 1000 && outL[999] == 999.0f && outR[999] == -999.0f);

    fifo.push (l.data(), r.data(), 1000, 48000.0);
    check ("at the same rate, the same run", fifo.getRun() == 1);
    check ("and popping no more than there are", fifo.pop (outL.data(), outR.data(), 1000) == 1000
                                                    && fifo.pop (outL.data(), outR.data(), 1000) == 0);

    // Filled past its capacity without being read: the rest is dropped
    for (int i = 0; i < Fifo::capacity / 1000 + 2; ++i)
        fifo.push (l.data(), r.data(), 1000, 48000.0);

    auto total = 0;

    while (const auto n = fifo.pop (outL.data(), outR.data(), 1000))
        total += n;

    check ("full, it drops what doesn't fit, and keeps what does", total == Fifo::capacity);

    fifo.push (l.data(), r.data(), 1000, 96000.0);
    check ("at another rate, a new run", fifo.getRun() == 2 && fifo.getSampleRate() == 96000.0);

    fifo.discard();
    check ("discarded, nothing's left", fifo.pop (outL.data(), outR.data(), 1000) == 0);
}

// Samples from before a change of rate aren't analysed with those after it, and the analysis
// takes the new rate: the FFT's length, and where each frequency is
static void testRateChange()
{
    Fifo fifo;
    Analyser a;
    int phase = 0;

    pushSine (fifo, 48000.0, 1000.0, 1.0f, 16, phase);
    a.read (fifo);
    pushSine (fifo, 48000.0, 1000.0, 1.0f, 8192, phase);
    a.read (fifo);
    check ("at 48 kHz: 4096 points", a.getFftSize() == 4096 && a.getSampleRate() == 48000.0);
    checkNear ("1 kHz reads 0 dB", levelAt (a, 1000.0), -1.0, 0.3);

    // The device switched to 96 kHz between two reads: some at the old rate still waiting
    pushSine (fifo, 48000.0, 1000.0, 1.0f, 2048, phase);
    phase = 0;
    pushSine (fifo, 96000.0, 5000.0, 1.0f, 512, phase);
    a.read (fifo);
    check ("at the new rate, it's prepared for it: 8192 points", a.getFftSize() == 8192 && a.getSampleRate() == 96000.0);
    checkNear ("and what was waiting from before is dropped, not analysed as if at 96 kHz", levelAt (a, 2000.0), -200.0, -90.0);

    pushSine (fifo, 96000.0, 5000.0, 1.0f, 16384, phase);
    check ("then what comes at the new rate is read", a.read (fifo));
    checkNear ("and 5 kHz reads 0 dB, where it is at 96 kHz", levelAt (a, 5000.0), -1.0, 0.3);
    checkNear ("with nothing left at 1 kHz", levelAt (a, 1000.0), -200.0, -70.0);

    // And back
    phase = 0;
    pushSine (fifo, 44100.0, 300.0, 0.5f, 16, phase);
    a.read (fifo);
    pushSine (fifo, 44100.0, 300.0, 0.5f, 8192, phase);
    a.read (fifo);
    check ("back down to 44.1 kHz, 4096 points again", a.getFftSize() == 4096 && a.getSampleRate() == 44100.0);
    checkNear ("and 300 Hz at -6 dBFS reads -6 dB", levelAt (a, 300.0), -7.0, -5.7);
}

// A tap made again has a FIFO that counts its runs from the start, so its first run at a new rate
// has the number of the last one's
static void testNewFifoAtAnotherRate()
{
    Fifo first, second;
    Analyser a;
    int phase = 0;
    pushSine (first, 48000.0, 1000.0, 1.0f, 256, phase);
    a.read (first);
    pushSine (second, 96000.0, 1000.0, 1.0f, 256, phase);
    a.read (second);
    check ("another FIFO, on a run of the same number at another rate: prepared for that rate",
           first.getRun() == second.getRun() && a.getSampleRate() == 96000.0 && a.getFftSize() == 8192);
}

static void testSilenceAndNaN()
{
    Fifo fifo;
    Analyser a;
    int phase = 0;
    pushSine (fifo, 48000.0, 1000.0, 1.0f, 16, phase);
    a.read (fifo);
    pushSine (fifo, 48000.0, 1000.0, 1.0f, 8192, phase);
    a.update (a.read (fifo), true);
    const auto start = a.levelBetween (990.0, 1010.0, Analyser::combined);

    // With no sound, it falls; the held peak falls more slowly
    for (int i = 0; i < MeterBallistics::refreshHz; ++i)
        a.update (false, false);

    check ("with no sound, it falls", a.levelBetween (990.0, 1010.0, Analyser::combined) < start - 20.0f);
    checkNear ("and its held peak, at 8 dB a second", start - a.heldBetween (990.0, 1010.0), 0.0, 9.0);

    // A sample that isn't a number doesn't stay in the curves
    float bad[256];
    std::fill (std::begin (bad), std::end (bad), std::numeric_limits<float>::quiet_NaN());
    bad[10] = std::numeric_limits<float>::infinity();
    fifo.push (bad, bad, 256, 48000.0);
    a.update (a.read (fifo), true);

    auto finite = true;

    for (const auto db : a.curve (Analyser::combined))
        finite = finite && std::isfinite (db);

    check ("samples that aren't numbers leave the curves as numbers", finite);
}

// A writer on one thread, switching rate now and then, and a reader on another
static void testTwoThreads()
{
    Fifo fifo;
    Analyser a;
    std::atomic<bool> stop { false };

    std::thread writer ([&]
    {
        int phase = 0, blocks = 0;

        while (! stop)
        {
            const auto rate = (blocks++ / 200) % 2 == 0 ? 48000.0 : 96000.0;
            pushSine (fifo, rate, 1000.0, 0.5f, 256, phase);
        }
    });

    auto reads = 0;
    auto rightRate = true;

    for (int i = 0; i < 3000; ++i)
    {
        if (a.read (fifo))
            ++reads;

        a.update (true, true);
        rightRate = rightRate && (a.getSampleRate() == 48000.0 || a.getSampleRate() == 96000.0)
                              && a.getFftSize() == (a.getSampleRate() == 48000.0 ? 4096 : 8192);
        std::this_thread::yield();
    }

    stop = true;
    writer.join();

    check ("read on another thread while written", reads > 0);
    check ("always prepared for one of the rates written, with its FFT", rightRate);
}

// Two averages of the same sine at two levels: their difference, at its frequency, whatever the
// width it's read over; and a longer average follows a change more slowly
static void testAverage()
{
    using SpectrumDsp::AverageSpectrum;
    AverageSpectrum averages[2];
    int phase = 0;

    for (int k = 0; k < 2; ++k)
    {
        Fifo fifo;
        Analyser a;
        pushSine (fifo, 48000.0, 1000.0, 0.1f, 256, phase);
        a.read (fifo);     // which starts at the rate, dropping what came before
        pushSine (fifo, 48000.0, 1000.0, k == 0 ? 0.1f : 0.2f, 8192, phase);
        a.read (fifo);
        a.analyse();
        for (int i = 0; i < 20; ++i)
            averages[k].add (a.getPower(), a.binHz());
    }

    checkNear ("average: twice the level is 6 dB more", averages[1].levelAround (1000.0, 1.0 / 6.0) - averages[0].levelAround (1000.0, 1.0 / 6.0), 5.9, 6.1);
    checkNear ("average: at 20 Hz, under a bin's width, a number", averages[0].levelAround (20.0, 1.0 / 6.0), -100.0, -60.0);
    checkNear ("average: past the last bin, a number", averages[0].levelAround (30000.0, 1.0 / 6.0), -100.0, -60.0);

    AverageSpectrum quick, slow;
    quick.setSeconds (1.0);
    slow.setSeconds (60.0);
    const std::vector<float> loud (2049, 1.0f), quiet (2049, 1.0e-4f);

    for (auto* a : { &quick, &slow })
    {
        for (int i = 0; i < 300; ++i) a->add (loud, 11.7);
        for (int i = 0; i < 60; ++i)  a->add (quiet, 11.7);
    }

    check ("average: a short one follows a change, a long one doesn't yet",
           quick.levelAround (1000.0, 0.2) < -15.0f && slow.levelAround (1000.0, 0.2) > -2.0f);
    quick.add (std::vector<float> (4097, 1.0f), 11.7);
    checkNear ("average: started again at a new size", quick.levelAround (1000.0, 0.2), -0.1, 0.1);
    quick.reset();
    check ("average: empty once reset", quick.isEmpty());
}

// In phase at 200 Hz, out of phase at 2 kHz, and only the left at 8 kHz
static void testStereoField()
{
    using Field = SpectrumDsp::StereoField;

    for (const double rate : { 44100.0, 96000.0 })
    {
        Fifo fifo;
        Analyser a;
        Field field;
        int phase = 0;

        for (int refresh = 0; refresh < 30; ++refresh)
        {
            std::vector<float> l ((size_t) (rate / 15.0)), r (l.size());
            for (size_t i = 0; i < l.size(); ++i, ++phase)
            {
                const auto s = [&] (double hz) { return 0.1f * (float) std::sin (2.0 * pi * hz * phase / rate); };
                l[i] = s (200.0) + s (2000.0) + s (8000.0);
                r[i] = s (200.0) - s (2000.0);
            }
            fifo.push (l.data(), r.data(), (int) l.size(), rate);
            a.read (fifo);
            field.update (a);
        }

        checkNear ("field: 200 Hz in phase", field.getCorrelation (8), 0.99, 1.0);
        checkNear ("field: 2 kHz out of phase", field.getCorrelation (18), -1.0, -0.99);
        checkNear ("field: 8 kHz on the left alone", field.getCorrelation (24), -0.3, 0.3);
        check ("field: sound at 2 kHz, none at 500 Hz", field.hasSound (18) && ! field.hasSound (12));
        checkNear ("field: band 18 is 2 kHz", Field::bandHz (18), 1999.0, 2001.0);
    }
}

int main()
{
    testOrders();
    testCalibration();
    testFifo();
    testRateChange();
    testNewFifoAtAnotherRate();
    testSilenceAndNaN();
    testTwoThreads();
    testAverage();
    testStereoField();

    if (failures > 0)
    {
        std::printf ("%d spectrum checks failed\n", failures);
        return 1;
    }

    std::printf ("All spectrum tests passed\n");
    return 0;
}
