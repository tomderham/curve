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

#include "MeterDsp.h"

#include <vector>

//==============================================================================
/**
    How loud up to four inputs are against each other, measured over the same moments, so that
    they can be compared as if they were equally loud: the Meter's Compare, and the A/B Switch's
    Match Levels.

    It keeps the loudness (K-weighted, as BS.1770) of the last blocks of 100 ms that have sound,
    up to as many as it's made for. A block counts where every input that's heard at all is over
    -70 LUFS, and any of them is no more than 10 LU under its own mean: so what's between notes
    and phrases, where one may only have a tail or some hiss, isn't compared.

    Audio thread, but for the constructor. No JUCE dependency.
*/
class LoudnessMatch
{
public:
    static constexpr int maxInputs = 4, maxChannels = 2;
    static constexpr int blocksPerSecond = 10;
    static constexpr float noLoudness = MeterDsp::noLoudness;

    explicit LoudnessMatch (int maxBlocksToKeep) : blocks ((size_t) std::max (1, maxBlocksToKeep)), window ((int) blocks.size()) {}

    void prepare (double sampleRate) noexcept
    {
        if (! (sampleRate > 0.0) || ! std::isfinite (sampleRate))
            sampleRate = 48000.0;

        weighting.prepare (sampleRate);
        samplesPerBlock = std::max (1, (int) std::lround (sampleRate / blocksPerSecond));
        reset();
    }

    void reset() noexcept
    {
        for (auto& input : states)
            input.fill ({});

        energy.fill (0.0);
        samplesDone = 0;
        next = count = 0;
        loudness.fill (noLoudness);
    }

    /** How many of the latest blocks with sound to go by, up to as many as it keeps. */
    void setWindow (int numBlocks) noexcept    { window = std::clamp (numBlocks, 1, (int) blocks.size()); }

    using Inputs = std::array<std::array<const float*, maxChannels>, maxInputs>;

    /** With no pointer for a channel an input hasn't got. Returns whether the loudness has been
        worked out again. */
    bool process (const Inputs& inputs, int numSamples) noexcept
    {
        bool isNew = false;

        for (int done = 0; done < numSamples;)
        {
            const auto length = std::min ({ numSamples - done, samplesPerBlock - samplesDone, (int) copy.size() });

            for (size_t k = 0; k < maxInputs; ++k)
            {
                for (size_t ch = 0; ch < maxChannels; ++ch)
                {
                    const auto* in = inputs[k][ch];

                    if (in == nullptr)
                        continue;

                    // One that isn't a number would stay in the filters for good
                    for (int i = 0; i < length; ++i)
                        copy[(size_t) i] = std::isfinite (in[done + i]) ? std::clamp (in[done + i], -1.0e6f, 1.0e6f) : 0.0f;

                    energy[k] += weighting.energyOf (states[k][ch], copy.data(), length);
                }
            }

            done += length;
            samplesDone += length;

            if (samplesDone == samplesPerBlock)
                isNew = finishBlock() || isNew;
        }

        return isNew;
    }

    /** In LUFS, over the blocks compared; noLoudness for an input that isn't heard. */
    float getLoudness (int input) const noexcept    { return loudness[(size_t) input]; }

    /** The blocks with sound it has, up to its window. */
    int getNumBlocks() const noexcept               { return std::min (count, window); }

private:
    using Block = std::array<float, maxInputs>;     // each input's mean square, weighted
    static constexpr float silence = 1.1724e-7f;    // -70 LUFS

    bool finishBlock() noexcept
    {
        Block block {};
        bool hasSound = false;

        for (size_t k = 0; k < maxInputs; ++k)
        {
            block[k] = (float) (energy[k] / samplesPerBlock);
            hasSound = hasSound || block[k] > silence;
        }

        energy.fill (0.0);
        samplesDone = 0;

        if (! hasSound)
            return false;

        blocks[(size_t) next] = block;
        next = (next + 1) % (int) blocks.size();
        count = std::min (count + 1, (int) blocks.size());
        workOut();
        return true;
    }

    template <typename Fn>
    void forEachBlock (Fn&& fn) const noexcept
    {
        const auto size = (int) blocks.size();

        for (int i = 1; i <= getNumBlocks(); ++i)
            fn (blocks[(size_t) ((next - i + size) % size)]);
    }

    void workOut() noexcept
    {
        std::array<double, maxInputs> sums {}, gates {};
        std::array<int, maxInputs> heard {};

        forEachBlock ([&] (const Block& b)
        {
            for (size_t k = 0; k < maxInputs; ++k)
                if (b[k] > silence)
                {
                    sums[k] += b[k];
                    ++heard[k];
                }
        });

        for (size_t k = 0; k < maxInputs; ++k)
            gates[k] = heard[k] > 0 ? 0.1 * sums[k] / heard[k] : 0.0;

        sums.fill (0.0);
        int used = 0;

        forEachBlock ([&] (const Block& b)
        {
            bool all = true, any = false;

            for (size_t k = 0; k < maxInputs; ++k)
                if (heard[k] > 0)
                {
                    all = all && b[k] > silence;
                    any = any || b[k] > gates[k];
                }

            if (! (all && any))
                return;

            ++used;
            for (size_t k = 0; k < maxInputs; ++k)
                sums[k] += b[k];
        });

        for (size_t k = 0; k < maxInputs; ++k)
            loudness[k] = heard[k] > 0 && used > 0 ? (float) KWeighting::energyToLufs (sums[k] / used) : noLoudness;
    }

    KWeighting weighting;
    std::array<std::array<KWeighting::State, maxChannels>, maxInputs> states {};
    std::array<double, maxInputs> energy {};
    std::array<float, 512> copy {};
    int samplesPerBlock = 4800, samplesDone = 0;

    std::vector<Block> blocks;
    int window, next = 0, count = 0;
    std::array<float, maxInputs> loudness { noLoudness, noLoudness, noLoudness, noLoudness };
};
