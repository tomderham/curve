/*
==============================================================================
   Copyright (c) Thomas Derham

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#pragma once

#include <algorithm>
#include <cmath>

//==============================================================================
/**
    Protects ears just after the audio was interrupted, which is when something that feeds back can
    start: for a while Curve's output is held to about as loud as it was before, and muted if what's
    played stays well above that.

    That's only after an interruption while Curve was playing, not as it opens. It can't tell a howl
    from music, only that it's much louder than what came before, so it's kept to that short time.
    At any time, it holds down what's louder than a full-scale sine wave over 100 ms, which music
    isn't, and mutes it if it stays: a loop that slipped through, or began otherwise. The audio's untouched but for these, so it stays
    bit-perfect.

    Levels are of the loudest output, as mean square over a block, falling back over 100 ms.

    Plain C++ so it can be tested without JUCE (tests/output-guard).
*/
namespace OutputGuard
{
    // Shorter, and it's a dropout; longer, and it was stopped on purpose
    inline constexpr double shortestGap = 0.2, longestGap = 30.0;

    inline constexpr double watchSeconds = 8.0, calmSeconds = 2.0, longestWatch = 20.0;
    inline constexpr double loudSeconds = 0.3, muteSeconds = 2.0, longestMute = 8.0, fadeSeconds = 0.5;

    // How loud it was before is taken as no less and no more than these, in dBFS
    inline constexpr double lowestReference = -24.0, highestReference = -12.0;
    inline constexpr double holdAbove = 3.0, muteAbove = 8.0;     // dB over it

    inline constexpr double extremeLevel = -2.5, extremeSeconds = 0.3;    // at any time, in dBFS

    enum class Event { none, watching, muted, finished };

    inline double toPower (double dB) noexcept   { return std::pow (10.0, dB * 0.1); }
    inline double toDb (double power) noexcept   { return 10.0 * std::log10 (std::max (power, 1.0e-12)); }

    /** For the audio thread. */
    class Processor
    {
    public:
        /** As the device starts. What it knows of the time before is kept. */
        void prepare (double newSampleRate) noexcept   { sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0; }

        /** secondsSinceLast: between the start of this callback and the last one's, or 0 if there was none. */
        Event process (float* const* channels, int numChannels, int numSamples, double secondsSinceLast) noexcept
        {
            if (numSamples <= 0)
                return Event::none;

            auto event = Event::none;
            const auto seconds = numSamples / sampleRate;
            const auto power = measure (channels, numChannels, numSamples);
            const bool valid = std::isfinite (power);

            if (secondsSinceLast >= shortestGap && secondsSinceLast <= longestGap)
            {
                if (! watching)
                    reference = std::clamp (loudest, toPower (lowestReference), toPower (highestReference));

                watching = true;
                elapsed = calm = loud = 0.0;
                level = 0.0;
                event = Event::watching;
            }

            level = valid ? std::max (power, level * std::exp (-seconds / 0.1)) : level;

            average += valid ? (power - average) * (1.0 - std::exp (-seconds / 0.1)) : 0.0;
            const auto highest = toPower (extremeLevel);

            // Held at the limit, a loop hovers around it, so it's over once it's well below
            extreme = ! valid || average > (extreme > 0.0 ? 0.5 * highest : highest) ? extreme + seconds : 0.0;
            const bool isExtreme = extreme >= extremeSeconds;

            // From here on it's as after an interruption
            if (isExtreme && ! watching)
            {
                reference = std::clamp (loudest, toPower (lowestReference), toPower (highestReference));
                watching = true;
                elapsed = calm = loud = 0.0;
            }

            if (! watching && gain == 1.0f && valid && average <= highest)
            {
                // Remembered for minutes: 6 dB down after each
                loudest = std::max (std::min (level, toPower (highestReference)), loudest * std::pow (10.0, -0.01 * seconds));
                return event;
            }

            auto target = average > highest ? (float) std::sqrt (highest / average) : 1.0f;

            if (watching)
            {
                elapsed += seconds;
                const auto limit = reference * toPower (holdAbove);
                calm = level <= limit ? calm + seconds : 0.0;

                if (muteLeft > 0.0)
                {
                    muteLeft -= seconds;
                    target = 0.0f;

                    if (muteLeft <= 0.0)
                        elapsed = calm = loud = 0.0;
                }
                else
                {
                    loud = ! valid || level > reference * toPower (muteAbove) ? loud + seconds : 0.0;

                    // Still held down after all this time, so it isn't let go of without a break
                    const bool stillHeld = elapsed >= longestWatch && calm == 0.0;

                    if (isExtreme || stillHeld || loud >= loudSeconds)
                    {
                        muteLeft = nextMute;
                        extreme = 0.0;
                        nextMute = std::min (longestMute, nextMute * 2.0);
                        target = 0.0f;
                        event = Event::muted;
                    }
                    else
                    {
                        if (level > limit)
                            target = std::min (target, (float) std::sqrt (limit / level));

                        if ((elapsed >= watchSeconds && calm >= calmSeconds) || elapsed >= longestWatch)
                        {
                            watching = false;
                            nextMute = muteSeconds;
                            event = Event::finished;
                        }
                    }
                }
            }

            apply (channels, numChannels, numSamples, target, valid, (float) (seconds / fadeSeconds));
            return event;
        }

        double getLevelDb() const noexcept       { return toDb (level); }
        double getReferenceDb() const noexcept   { return toDb (reference); }
        bool isWatching() const noexcept         { return watching; }

    private:
        static double measure (const float* const* channels, int numChannels, int numSamples) noexcept
        {
            double highest = 0.0;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                if (const auto* data = channels[ch])
                {
                    float sum = 0.0f;
                    for (int i = 0; i < numSamples; ++i)
                        sum += data[i] * data[i];

                    if (! std::isfinite (sum))
                        return sum;

                    highest = std::max (highest, (double) sum / numSamples);
                }
            }

            return highest;
        }

        // Down within the block, up over fadeSeconds
        void apply (float* const* channels, int numChannels, int numSamples, float target, bool valid, float mostUp) noexcept
        {
            const auto from = gain;
            gain = target < gain ? target : std::min (target, gain + mostUp);

            for (int ch = 0; ch < numChannels; ++ch)
            {
                if (auto* data = channels[ch])
                {
                    // Cleared, as multiplying by nothing would leave a sample that isn't a number
                    if (! valid || (from == 0.0f && gain == 0.0f))
                        std::fill (data, data + numSamples, 0.0f);
                    else if (from != 1.0f || gain != 1.0f)
                        for (int i = 0; i < numSamples; ++i)
                            data[i] *= from + (gain - from) * (float) (i + 1) / (float) numSamples;
                }
            }
        }

        double sampleRate = 48000.0;
        double level = 0.0, average = 0.0, loudest = 0.0, reference = 0.0;
        double elapsed = 0.0, calm = 0.0, loud = 0.0, extreme = 0.0, muteLeft = 0.0, nextMute = muteSeconds;
        float gain = 1.0f;
        bool watching = false;
    };
}
