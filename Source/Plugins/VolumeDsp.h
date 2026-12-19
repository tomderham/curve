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

//==============================================================================
/**
    The Volume node's processing: a volume pedal, and an automatic swell.

    Pedal: Position sets the level, on an audio taper (its square, so halfway is -12 dB), from Min
    Volume at the heel (silence when Min Volume is off) to unity at the toe. It glides over 20 ms,
    so a pedal or a MIDI controller's steps don't zipper.

    Swell: each new note fades in from silence over Rise, on a raised-cosine curve, as a player
    rolling the volume knob up after picking: the classic volume swell, without the hands. A note
    starts when the level, louder than Sensitivity, jumps 6 dB over its recent average. A new pick
    after the swell has come up restarts it, even over a note still ringing, with a 4 ms dip so it
    doesn't click; picks while it's still rising, or within 0.5 s of its start, join it, so a slowly
    strummed chord swells once instead of restarting on every string. Once
    the level has stayed under Sensitivity for 80 ms, the swell falls back to silence over 50 ms,
    ready for the next note. Notes quieter than Sensitivity stay silent. Position sets the level in
    Swell too, so an expression pedal stays the master volume.

    The detector takes the loudest channel, and every channel gets the same gain, so the stereo
    image holds. Switching off (active false) glides the gain to unity over 15 ms. No latency, no
    allocation.
*/
namespace VolumeDsp
{
constexpr double pi = 3.14159265358979323846;

enum Mode { pedal = 0, swell = 1 };

constexpr double minRiseSeconds = 0.05, maxRiseSeconds = 4.0;
constexpr double minSensitivityDb = -70.0, maxSensitivityDb = -10.0;
constexpr double minVolumeFloorDb = -60.0;      // Min Volume's lowest setting above Off

constexpr double glideSeconds = 0.02, bypassSeconds = 0.015;
constexpr double dipSeconds = 0.004, fallSeconds = 0.05, quietSeconds = 0.08, refractorySeconds = 0.06;
constexpr double strumSeconds = 0.5;            // picks this soon after a swell starts join it
constexpr double onsetRatio = 2.0;              // 6 dB over the recent average
constexpr double fastReleaseSeconds = 0.015, averageSeconds = 0.08;

struct Controls
{
    int mode = pedal;
    double position = 1.0;          // 0 heel .. 1 toe
    double minVolumeDb = -1000.0;   // at or below minVolumeFloorDb - 1: Off (silence at the heel)
    double riseSeconds = 0.6;
    double sensitivityDb = -45.0;
    bool active = true;
};

/** The pedal's level for a position: its square, from Min Volume up to unity. */
inline double pedalGain (double position, double minVolumeDb) noexcept
{
    const double p = std::clamp (position, 0.0, 1.0);
    const double floor = minVolumeDb < minVolumeFloorDb - 0.5 ? 0.0 : std::pow (10.0, std::min (0.0, minVolumeDb) / 20.0);
    return floor + (1.0 - floor) * p * p;
}

//==============================================================================
class Volume
{
public:
    void setControls (const Controls& c) noexcept    { controls = c; }

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        glideCoefficient = coefficient (glideSeconds);
        bypassStep = 1.0 / (bypassSeconds * sampleRate);
        fastRelease = std::exp (-1.0 / (fastReleaseSeconds * sampleRate));
        averageCoefficient = coefficient (averageSeconds);
        dipStep = 1.0 / (dipSeconds * sampleRate);
        fallStep = 1.0 / (fallSeconds * sampleRate);
        quietLimit = (int) (quietSeconds * sampleRate);
        refractoryLimit = (int) (refractorySeconds * sampleRate);
        strumLimit = (int) (strumSeconds * sampleRate);
        reset();
    }

    void reset() noexcept
    {
        level = pedalGain (controls.position, controls.minVolumeDb);
        bypass = controls.active ? 0.0 : 1.0;
        fast = average = 0.0;
        stage = controls.mode == swell ? Stage::silent : Stage::open;
        swellGain = controls.mode == swell ? 0.0 : 1.0;
        progress = 0.0;
        quiet = refractory = sinceStart = 0;
        armed = true;
        gainNow = (float) total();
    }

    /** Processes in place: every channel gets the same gain. */
    void process (float* const* channels, int numChannels, int numSamples) noexcept
    {
        // A NaN or infinity let in would stay in the filters for good: silence instead
        for (int c = 0; c < numChannels; ++c)
            for (int n = 0; n < numSamples; ++n)
                if (! std::isfinite (channels[c][n]))
                    channels[c][n] = 0.0f;

        const double target = pedalGain (controls.position, controls.minVolumeDb);
        const double threshold = std::pow (10.0, std::clamp (controls.sensitivityDb, minSensitivityDb, maxSensitivityDb) / 20.0);
        const double riseStep = 1.0 / (std::clamp (controls.riseSeconds, minRiseSeconds, maxRiseSeconds) * sampleRate);
        const bool swelling = controls.mode == swell;

        for (int n = 0; n < numSamples; ++n)
        {
            level += glideCoefficient * (target - level);
            if (std::abs (target - level) < 1.0e-6)
                level = target;

            const double bypassTarget = controls.active ? 0.0 : 1.0;
            bypass = bypassTarget > bypass ? std::min (bypassTarget, bypass + bypassStep) : std::max (bypassTarget, bypass - bypassStep);

            if (swelling)
            {
                float peak = 0.0f;
                for (int c = 0; c < numChannels; ++c)
                    peak = std::max (peak, std::abs (channels[c][n]));
                detect ((double) peak, threshold, riseStep);
            }
            else if (stage != Stage::open)
            {
                // Back to Pedal: the swell opens fully, gliding
                swellGain += glideCoefficient * (1.0 - swellGain);
                if (1.0 - swellGain < 1.0e-6)
                {
                    swellGain = 1.0;
                    stage = Stage::open;
                }
            }

            const auto g = (float) total();
            for (int c = 0; c < numChannels; ++c)
                channels[c][n] *= g;
            gainNow = g;
        }

        // Switched to Swell from Pedal: the next note swells
        if (swelling && stage == Stage::open)
            stage = Stage::held;
    }

    /** The gain the last sample got. */
    float currentGain() const noexcept    { return gainNow; }

private:
    enum class Stage { open, silent, dipping, rising, held, falling };

    double coefficient (double seconds) const noexcept    { return 1.0 - std::exp (-1.0 / (seconds * sampleRate)); }

    double total() const noexcept
    {
        const double g = level * swellGain;
        return g + bypass * (1.0 - g);
    }

    void detect (double peak, double threshold, double riseStep) noexcept
    {
        fast = std::max (peak, fast * fastRelease);
        average += averageCoefficient * (fast - average);
        const bool loud = fast > threshold;

        if (refractory > 0)
            --refractory;
        else if (! armed && (fast < 1.4 * average || ! loud))
            armed = true;

        if (sinceStart < strumLimit)
            ++sinceStart;
        if (armed && loud && fast > onsetRatio * average)
        {
            armed = false;
            refractory = refractoryLimit;
            quiet = 0;
            // A new note: from silence it rises at once; over a sounding one that has come up, it
            // dips first. One while the swell is still rising, or just after it began (the next
            // strings of a strummed chord), joins the swell under way.
            const bool joins = stage == Stage::dipping || stage == Stage::rising || (stage == Stage::held && sinceStart < strumLimit);
            if (! joins)
            {
                progress = 0.0;
                sinceStart = 0;
                stage = swellGain > 0.0 ? Stage::dipping : Stage::rising;
            }
        }

        quiet = loud ? 0 : quiet + 1;
        if (quiet > quietLimit && stage != Stage::silent)
            stage = Stage::falling;

        switch (stage)
        {
            case Stage::dipping:
                swellGain = std::max (0.0, swellGain - dipStep);
                if (swellGain <= 0.0)
                    stage = Stage::rising;
                break;

            case Stage::rising:
                progress = std::min (1.0, progress + riseStep);
                swellGain = 0.5 - 0.5 * std::cos (pi * progress);
                if (progress >= 1.0)
                    stage = Stage::held;
                break;

            case Stage::falling:
                swellGain = std::max (0.0, swellGain - fallStep);
                if (swellGain <= 0.0)
                    stage = Stage::silent;
                break;

            case Stage::open:
            case Stage::silent:
            case Stage::held:
                break;
        }
    }

    Controls controls;
    double sampleRate = 48000.0;
    double glideCoefficient = 0.001, bypassStep = 0.001, fastRelease = 0.999, averageCoefficient = 0.001;
    double dipStep = 0.005, fallStep = 0.0004;
    int quietLimit = 3840, refractoryLimit = 2880, strumLimit = 24000, sinceStart = 0;

    double level = 1.0, bypass = 0.0, fast = 0.0, average = 0.0, swellGain = 1.0, progress = 0.0;
    Stage stage = Stage::open;
    int quiet = 0, refractory = 0;
    bool armed = true;
    float gainNow = 1.0f;
};

} // namespace VolumeDsp
