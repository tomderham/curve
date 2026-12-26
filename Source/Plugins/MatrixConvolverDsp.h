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

// The Matrix Convolver's player, with no JUCE, so the tests build it on its own: around an engine
// from ConvolutionDsp.h with any number of inputs and outputs, and nothing between the IRs and the
// outputs. No level match, no filters, no mix. Engines are built elsewhere (a loader thread) and
// handed over without locks; changing the set crossfades from all of the old one to all of the new
// over 50 ms. With no engine, an empty one, or one with more channels than there are, it's silent:
// uncorrected sound could harm a tweeter or a subwoofer.

#include "ConvolutionDsp.h"

namespace MatrixConvolverDsp
{

using Engine = ConvolutionDsp::Engine;

class Player
{
public:
    static constexpr double fadeSeconds = 0.05;

    Player() = default;
    ~Player()
    {
        delete current;
        delete previous;
        delete incoming.exchange (nullptr);
        delete retired.exchange (nullptr);
    }
    Player (const Player&) = delete;
    Player& operator= (const Player&) = delete;

    /** Off the audio thread, while it isn't running. An engine for another rate is dropped here;
        the caller offers a new one. */
    void prepare (double sampleRate, int numInputs, int numOutputs, int maxBlock)
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        blockSize = std::max (1, maxBlock);
        if (current != nullptr && ! isForThisRate (*current))
        {
            delete current;
            current = nullptr;
            lastSeconds.store (0.0);
        }
        delete previous;
        previous = nullptr;

        const auto make = [this] (std::vector<std::vector<float>>& buffers, std::vector<float*>& pointers, int channels)
        {
            buffers.assign ((size_t) std::max (0, channels), std::vector<float> ((size_t) blockSize, 0.0f));
            pointers.clear();
            for (auto& b : buffers)
                pointers.push_back (b.data());
        };
        make (dry, dryPointers, numInputs);
        make (wet, wetPointers, numOutputs);
        make (wetOld, wetOldPointers, numOutputs);
        reset();
    }

    void reset() noexcept
    {
        if (current != nullptr)
            current->reset();
        if (previous != nullptr)
            previous->reset();
        fade = 1.0;
    }

    /** Hands an engine over, from any thread; one offered before it was taken is deleted here. An
        empty engine means silence. */
    void offer (std::unique_ptr<Engine> engine)
    {
        delete incoming.exchange (engine.release(), std::memory_order_acq_rel);
    }

    /** An engine the audio thread has finished with, for the caller to delete. */
    std::unique_ptr<Engine> takeRetired() noexcept
    {
        return std::unique_ptr<Engine> (retired.exchange (nullptr, std::memory_order_acq_rel));
    }

    /** The longest IR, in seconds. Any thread. */
    double irSeconds() const noexcept { return lastSeconds.load(); }

    /** In place: the first channels hold the inputs, and get the outputs. As many of each as it
        was prepared for; any length. */
    void process (float* const* channels, int numSamples) noexcept
    {
        takeIncoming();
        for (int start = 0; start < numSamples; start += blockSize)
            processChunk (channels, start, std::min (blockSize, numSamples - start));
    }

private:
    bool isForThisRate (const Engine& e) const noexcept { return std::abs (e.sampleRate() - rate) < 0.01; }

    bool canPlay (const Engine* e) const noexcept
    {
        return e != nullptr && ! e->isEmpty() && e->numInputs() <= (int) dry.size() && e->numOutputs() <= (int) wet.size();
    }

    void takeIncoming() noexcept
    {
        // One change at a time: the last must have finished fading, and its engine been collected
        if (previous != nullptr || retired.load (std::memory_order_acquire) != nullptr)
            return;

        Engine* e = incoming.exchange (nullptr, std::memory_order_acq_rel);
        if (e == nullptr)
            return;

        if (! isForThisRate (*e))
        {
            retired.store (e, std::memory_order_release);
            return;
        }

        previous = current;
        current = e;
        fade = 0.0;
        lastSeconds.store ((double) e->length() / rate);
    }

    void render (Engine* e, std::vector<std::vector<float>>& buffers, const std::vector<float*>& pointers, int n) noexcept
    {
        const int used = canPlay (e) ? e->numOutputs() : 0;
        if (used > 0)
            e->process (dryPointers.data(), pointers.data(), n);
        for (size_t o = (size_t) used; o < buffers.size(); ++o)
            std::fill (buffers[o].begin(), buffers[o].begin() + n, 0.0f);
    }

    void processChunk (float* const* channels, int start, int n) noexcept
    {
        // One that isn't a number would stay in the engine for as long as its IRs
        for (size_t i = 0; i < dry.size(); ++i)
            std::transform (channels[i] + start, channels[i] + start + n, dry[i].begin(),
                            [] (float x) { return std::isfinite (x) ? x : 0.0f; });

        render (current, wet, wetPointers, n);

        if (fade < 1.0)
        {
            render (previous, wetOld, wetOldPointers, n);
            const double step = 1.0 / (fadeSeconds * rate);
            for (size_t o = 0; o < wet.size(); ++o)
                for (int k = 0; k < n; ++k)
                {
                    const float f = (float) std::min (1.0, fade + step * k);
                    wet[o][(size_t) k] = wetOld[o][(size_t) k] + f * (wet[o][(size_t) k] - wetOld[o][(size_t) k]);
                }
            fade = std::min (1.0, fade + step * n);
        }

        // Faded out: left for the loader to delete
        if (fade >= 1.0 && previous != nullptr && retired.load (std::memory_order_acquire) == nullptr)
        {
            retired.store (previous, std::memory_order_release);
            previous = nullptr;
        }

        for (size_t o = 0; o < wet.size(); ++o)
            std::copy (wet[o].begin(), wet[o].begin() + n, channels[o] + start);
    }

    double rate = 48000.0;
    int blockSize = 1;
    double fade = 1.0;
    Engine* current = nullptr;
    Engine* previous = nullptr;
    std::atomic<Engine*> incoming { nullptr }, retired { nullptr };
    std::atomic<double> lastSeconds { 0.0 };
    std::vector<std::vector<float>> dry, wet, wetOld;
    std::vector<float*> dryPointers, wetPointers, wetOldPointers;
};

}
