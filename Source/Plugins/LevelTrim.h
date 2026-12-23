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

namespace Curve
{
/** A flat gain after an effect's model, so its models come out at about the same level: the
    circuit's tone and movement stay as they are. Glides across a block when it changes; after
    reset(), it starts at the first gain it's given. */
class LevelTrim
{
public:
    void reset() noexcept { started = false; }

    void process (float* const* data, int numChannels, int numSamples, float gain) noexcept
    {
        if (numSamples <= 0)
            return;

        const float from = started ? running : gain, step = (gain - from) / (float) numSamples;
        running = gain;
        started = true;

        if (from == 1.0f && gain == 1.0f)
            return;

        for (int ch = 0; ch < numChannels; ++ch)
            for (int n = 0; n < numSamples; ++n)
                data[ch][n] *= from + step * (float) (n + 1);
    }

private:
    float running = 1.0f;
    bool started = false;
};
} // namespace Curve
