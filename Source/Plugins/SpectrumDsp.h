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

// A spectrum's analysis, for the Meter's Spectrum view and the Parametric EQ's graph: the samples
// passed from the audio thread, and their log-frequency spectrum, smoothed for display. Drawing is
// left to the views. No JUCE dependency, so tests/spectrum-dsp can check it.

#include <vecLib/vDSP.h>   // just vDSP: Accelerate.h brings in CarbonCore, whose global pi clashes

#include "MeterBallistics.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace SpectrumDsp
{

//==============================================================================
/**
    Stereo samples from the audio thread to the message thread, with the rate they were played at.
    One writer and one reader. When the writer's rate changes, it starts a new run, and the reader
    drops whatever came before it (see Analyser::read()), so samples at two rates are never
    analysed together. If the reader falls behind, the writer drops samples: it's only a display.
*/
class Fifo
{
public:
    static constexpr int capacity = 1 << 16;    // over a sixth of a second even at 384 kHz

    Fifo() : left ((size_t) capacity), right ((size_t) capacity) {}

    /** Audio thread, in either precision. Mono can pass the same channel twice. */
    template <typename Sample>
    void push (const Sample* l, const Sample* r, int numSamples, double sampleRate) noexcept
    {
        // Before the samples, so a reader that sees them sees the new run too
        if (sampleRate < writtenRate || sampleRate > writtenRate)   // !=, without -Wfloat-equal
        {
            writtenRate = sampleRate;
            rate.store (sampleRate, std::memory_order_relaxed);
            run.fetch_add (1, std::memory_order_release);
        }

        const auto w = writeIndex.load (std::memory_order_relaxed);
        const auto free = (uint32_t) capacity - (w - readIndex.load (std::memory_order_acquire));
        const auto count = std::min ((uint32_t) std::max (0, numSamples), free);

        for (uint32_t i = 0; i < count; ++i)
        {
            left[(w + i) & mask] = (float) l[i];
            right[(w + i) & mask] = (float) r[i];
        }

        writeIndex.store (w + count, std::memory_order_release);
    }

    /** Message thread: up to maxSamples into each channel; how many it gave. */
    int pop (float* l, float* r, int maxSamples) noexcept
    {
        const auto rd = readIndex.load (std::memory_order_relaxed);
        const auto count = std::min ((uint32_t) std::max (0, maxSamples), writeIndex.load (std::memory_order_acquire) - rd);

        for (uint32_t i = 0; i < count; ++i)
        {
            l[i] = left[(rd + i) & mask];
            r[i] = right[(rd + i) & mask];
        }

        readIndex.store (rd + count, std::memory_order_release);
        return (int) count;
    }

    /** Message thread: drops everything written so far. */
    void discard() noexcept
    {
        readIndex.store (writeIndex.load (std::memory_order_acquire), std::memory_order_release);
    }

    /** Message thread: which run the writer is in, and its rate. */
    uint32_t getRun() const noexcept        { return run.load (std::memory_order_acquire); }
    double getSampleRate() const noexcept   { return rate.load (std::memory_order_relaxed); }

private:
    static constexpr uint32_t mask = (uint32_t) capacity - 1;

    std::vector<float> left, right;
    std::atomic<uint32_t> writeIndex { 0 }, readIndex { 0 }, run { 0 };
    std::atomic<double> rate { 0.0 };
    double writtenRate = 0.0;   // the writer's
};

//==============================================================================
/** A real FFT through vDSP, as power per bin. */
class PowerFft
{
public:
    explicit PowerFft (int order)
        : log2n (order), n (1 << order), setup (vDSP_create_fftsetup ((vDSP_Length) order, kFFTRadix2)),
          re ((size_t) n / 2), im ((size_t) n / 2) {}

    ~PowerFft() { if (setup != nullptr) vDSP_destroy_fftsetup (setup); }
    PowerFft (const PowerFft&) = delete;
    PowerFft& operator= (const PowerFft&) = delete;

    int size() const noexcept   { return n; }

    /** n samples in; n / 2 + 1 bins out, each |X[k]|^2 of the unscaled transform. */
    void power (const float* time, float* bins) noexcept
    {
        DSPSplitComplex z { re.data(), im.data() };
        vDSP_ctoz (reinterpret_cast<const DSPComplex*> (time), 2, &z, 1, (vDSP_Length) (n / 2));
        vDSP_fft_zrip (setup, &z, 1, (vDSP_Length) log2n, kFFTDirection_Forward);

        // vDSP's forward transform is twice the usual one; bin 0 packs DC and Nyquist
        bins[0] = 0.25f * re[0] * re[0];
        bins[n / 2] = 0.25f * im[0] * im[0];

        for (int k = 1; k < n / 2; ++k)
            bins[k] = 0.25f * (re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k]);
    }

private:
    int log2n, n;
    FFTSetup setup;
    std::vector<float> re, im;
};

//==============================================================================
/**
    The spectrum of the last FFT's worth of samples, of each channel and of both combined, eased
    for display at MeterBallistics::refreshHz, with a held peak of the combined. Message thread.

    The FFT is longer at higher rates, so its bins are as many Hz wide whatever the rate: 4096
    points at 44.1 or 48 kHz, 8192 at 88.2 or 96 kHz, and so on, about 11 Hz a bin.
*/
class Analyser
{
public:
    enum Curve { left = 0, right = 1, combined = 2 };

    static constexpr float floorDb = -100.0f;

    Analyser()  { prepare (48000.0); }

    /** The FFT's order for a rate: 12 at 44.1 or 48 kHz, one more each time it doubles. */
    static int orderFor (double sampleRate) noexcept
    {
        const auto doublings = sampleRate > 0.0 ? std::round (std::log2 (sampleRate / 48000.0)) : 0.0;
        return std::clamp (12 + (int) doublings, 11, 15);
    }

    /** For samples at this rate, starting again from silence. */
    void prepare (double newRate)
    {
        sampleRate = newRate > 0.0 ? newRate : 48000.0;
        const auto order = orderFor (sampleRate);

        if (fft == nullptr || fft->size() != 1 << order)
        {
            fft = std::make_unique<PowerFft> (order);
            const auto n = (size_t) fft->size();

            // Hann, as JUCE's WindowingFunction makes it, so the calibration below holds
            window.resize (n);

            for (size_t i = 0; i < n; ++i)
                window[i] = 0.5f - 0.5f * std::cos (2.0f * 3.14159265358979f * (float) i / (float) (n - 1));

            for (auto& h : history)
                h.assign (n, 0.0f);

            windowed.assign (n, 0.0f);
            power.assign (n / 2 + 1, 0.0f);

            for (auto* curves : { &targetDb, &smoothedDb })
                for (auto& c : *curves)
                    c.assign (n / 2 + 1, floorDb);

            heldDb.assign (n / 2 + 1, floorDb);
        }

        reset();
    }

    /** Back to silence, as before it's shown again. */
    void reset()
    {
        for (auto& h : history)
            std::fill (h.begin(), h.end(), 0.0f);

        for (auto* curves : { &targetDb, &smoothedDb })
            for (auto& c : *curves)
                std::fill (c.begin(), c.end(), floorDb);

        std::fill (heldDb.begin(), heldDb.end(), floorDb);
        writeIndex = 0;
    }

    /** Takes what's waiting in the FIFO, up to a FIFO's worth, so a writer that keeps it full
        can't keep it reading. At a new rate, drops what came before it and prepares for the new
        one. Returns whether there were any new samples. */
    bool read (Fifo& fifo)
    {
        auto gotAny = false;

        // A new run that begins while reading: what was read may be from both rates, so it's
        // read again. A few times at most: if the rate keeps changing, the next refresh tries
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            // The rate too: a FIFO made since the last read counts its runs from the start again
            const auto rate = fifo.getSampleRate();

            if (const auto run = fifo.getRun(); run != seenRun || (rate > 0.0 && std::abs (rate - sampleRate) > 0.0))
            {
                seenRun = run;
                fifo.discard();
                prepare (fifo.getSampleRate());
                gotAny = false;
            }

            const auto n = fft->size();

            for (auto budget = Fifo::capacity; budget > 0;)
            {
                const auto wanted = std::min (n - writeIndex, budget);
                const auto got = fifo.pop (history[0].data() + writeIndex, history[1].data() + writeIndex, wanted);

                gotAny = gotAny || got > 0;
                writeIndex = (writeIndex + got) % n;
                budget -= got;

                if (got < wanted)
                    break;
            }

            if (fifo.getRun() == seenRun)
                return gotAny;
        }

        // Still changing: nothing from this refresh, rather than something from two rates
        reset();
        return false;
    }

    /** Once a refresh: analyses what's new, if there's sound, and eases the curves toward it. */
    void update (bool hadNewSamples, bool hasAudio)
    {
        if (hadNewSamples && hasAudio)
            analyse();
        else if (! hasAudio)    // with a large buffer, some refreshes have nothing new: as it was
            for (auto& c : targetDb)
                std::fill (c.begin(), c.end(), floorDb);

        const auto bins = numBins();

        for (size_t c = 0; c < targetDb.size(); ++c)
        {
            for (size_t i = 0; i < bins; ++i)
            {
                const auto rate = targetDb[c][i] > smoothedDb[c][i] ? rise : fall;
                smoothedDb[c][i] += rate * (targetDb[c][i] - smoothedDb[c][i]);
            }
        }

        for (size_t i = 0; i < bins; ++i)
            heldDb[i] = std::max (smoothedDb[combined][i], heldDb[i] - holdFall);
    }

    /** The FFT of the last samples, straight into the targets the curves ease toward. */
    void analyse()
    {
        const auto n = (size_t) fft->size();
        const auto bins = numBins();

        // A Hann window halves the amplitude. Calibrated so a sine at 0 dBFS reads 0 dB
        const auto scale = 4.0f / (float) n;
        const auto toDb = [] (float p) { return std::max (floorDb, 10.0f * std::log10 (p + 1.0e-12f)); };

        std::vector<float>& total = targetDb[combined];
        std::fill (total.begin(), total.end(), 0.0f);

        for (size_t ch = 0; ch < history.size(); ++ch)
        {
            for (size_t i = 0; i < n; ++i)
            {
                // One that isn't a number would stay in the smoothing for good
                const auto sample = history[ch][((size_t) writeIndex + i) % n];
                windowed[i] = std::isfinite (sample) ? std::clamp (sample, -1.0e6f, 1.0e6f) * window[i] : 0.0f;
            }

            fft->power (windowed.data(), power.data());

            for (size_t i = 0; i < bins; ++i)
            {
                const auto p = power[i] * scale * scale;
                targetDb[ch][i] = toDb (p);
                total[i] += p;
            }
        }

        // Powers add, so that anti-phase content doesn't vanish as a sum of samples would
        for (size_t i = 0; i < bins; ++i)
            total[i] = toDb (total[i] / 2.0f);
    }

    /** The level drawn between two frequencies: between bins, Catmull-Rom; where they span
        several, the highest, so narrow peaks still show. */
    float levelBetween (double fromHz, double toHz, Curve c) const noexcept     { return levelBetween (fromHz, toHz, smoothedDb[(size_t) c]); }
    float heldBetween (double fromHz, double toHz) const noexcept               { return levelBetween (fromHz, toHz, heldDb); }

    double getSampleRate() const noexcept   { return sampleRate; }
    int getFftSize() const noexcept         { return fft->size(); }
    size_t numBins() const noexcept         { return (size_t) fft->size() / 2 + 1; }
    double binHz() const noexcept           { return sampleRate / fft->size(); }

    const std::vector<float>& curve (Curve c) const noexcept    { return smoothedDb[(size_t) c]; }
    const std::vector<float>& held() const noexcept             { return heldDb; }

private:
    float levelBetween (double fromHz, double toHz, const std::vector<float>& bins) const noexcept
    {
        const auto first = (float) (fromHz / binHz()), last = (float) (toHz / binHz());
        auto db = interpolated (bins, first);

        for (auto i = (int) std::ceil (first); i <= (int) last && i < (int) bins.size(); ++i)
            db = std::max (db, bins[(size_t) i]);

        return db;
    }

    static float interpolated (const std::vector<float>& bins, float position) noexcept
    {
        const auto i = std::clamp ((int) position, 1, (int) bins.size() - 3);
        const auto t = std::clamp (position - (float) i, 0.0f, 1.0f);
        const auto p0 = bins[(size_t) i - 1], p1 = bins[(size_t) i], p2 = bins[(size_t) i + 1], p3 = bins[(size_t) i + 2];

        return p1 + 0.5f * t * (p2 - p0 + t * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + t * (3.0f * (p1 - p2) + p3 - p0)));
    }

    const float rise = MeterBallistics::easing (0.036), fall = MeterBallistics::easing (0.134);
    const float holdFall = 8.0f / (float) MeterBallistics::refreshHz;    // dB a refresh: 8 dB a second

    double sampleRate = 0.0;
    std::unique_ptr<PowerFft> fft;
    std::vector<float> window, windowed, power;
    std::array<std::vector<float>, 2> history;
    std::array<std::vector<float>, 3> targetDb, smoothedDb;
    std::vector<float> heldDb;
    int writeIndex = 0;     // where the next sample goes in the history
    uint32_t seenRun = 0;
};

} // namespace SpectrumDsp
