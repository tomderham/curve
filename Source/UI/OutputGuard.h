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
#include <atomic>
#include <cmath>
#include <cstdint>
#include <utility>

//==============================================================================
/**
    Protects ears just after the audio was interrupted, which is when something that feeds back can
    start: for a while Curve's output is held to about as loud as it was before, and muted if what's
    played stays well above that.

    That's only after an interruption while Curve was playing, not as it opens. It can't tell a howl
    from music, only that it's much louder than what came before, so it's kept to that short time.
    At any other time the audio's untouched, however loud, so it stays bit-perfect: a distorted guitar
    over music can stay louder than a full-scale sine wave, so no level is a howl's alone.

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
    inline constexpr double lowestReference = -24.0, highestReference = -3.0;
    inline constexpr double holdAbove = 3.0, muteAbove = 8.0;     // dB over it

    // The setting, on unless it's turned off in Preferences
    inline constexpr const char* settingKey = "outputGuard";
    inline std::atomic<bool> enabled { true };

    // When it last muted, in juce::Time::getMillisecondCounter()'s, or 0: said in the status bar for a while
    inline std::atomic<std::uint32_t> lastMutedMs { 0 };

    enum class Event { none, watching, muted, finished };

    inline double toPower (double dB) noexcept   { return std::pow (10.0, dB * 0.1); }
    inline double toDb (double power) noexcept   { return 10.0 * std::log10 (std::max (power, 1.0e-12)); }

    /** For the audio thread. */
    class Processor
    {
    public:
        /** As the device starts. What it knows of the time before is kept. With inputChanged, Curve's
            input has been opened or closed since it last ran, so something else is about to be
            played: how loud it was before says nothing, so it's held to full scale instead. */
        void prepare (double newSampleRate, bool inputChanged = false) noexcept
        {
            sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
            expectsOther = expectsOther || inputChanged;
        }

        /** secondsSinceLast: between the start of this callback and the last one's, or 0 if there was none. */
        Event process (float* const* channels, int numChannels, int numSamples, double secondsSinceLast) noexcept
        {
            if (numSamples <= 0)
                return Event::none;

            // Turned off, it lets go of what it was holding, and doesn't measure anything. Turned on
            // again, it doesn't know how loud it was before, so an interruption right then is held to
            // full scale, as when something else is about to be played
            if (! enabled.load (std::memory_order_relaxed))
            {
                watching = false;
                muteLeft = 0.0;
                nextMute = muteSeconds;
                level = loudest = 0.0;
                expectsOther = true;

                if (gain != 1.0f)
                    apply (channels, numChannels, numSamples, 1.0f, true, (float) (numSamples / sampleRate / fadeSeconds));

                return Event::none;
            }

            const bool isOther = std::exchange (expectsOther, false);
            auto event = Event::none;
            const auto seconds = numSamples / sampleRate;
            const auto power = measure (channels, numChannels, numSamples);
            const bool valid = std::isfinite (power);

            if (secondsSinceLast >= shortestGap && secondsSinceLast <= longestGap)
            {
                if (isOther)
                    reference = toPower (highestReference);
                else if (! watching)
                    reference = std::clamp (loudest, toPower (lowestReference), toPower (highestReference));

                watching = true;
                elapsed = calm = loud = 0.0;
                level = 0.0;
                event = Event::watching;
            }

            level = valid ? std::max (power, level * std::exp (-seconds / 0.1)) : level;

            if (! watching && gain == 1.0f && valid)
            {
                // Remembered for minutes: 6 dB down after each
                loudest = std::max (std::min (level, toPower (highestReference)), loudest * std::pow (10.0, -0.01 * seconds));
                return event;
            }

            auto target = 1.0f;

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

                    if (stillHeld || loud >= loudSeconds)
                    {
                        muteLeft = nextMute;
                        nextMute = std::min (longestMute, nextMute * 2.0);
                        target = 0.0f;
                        event = Event::muted;
                    }
                    else
                    {
                        if (level > limit)
                            target = (float) std::sqrt (limit / level);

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
        double level = 0.0, loudest = 0.0, reference = 0.0;
        double elapsed = 0.0, calm = 0.0, loud = 0.0, muteLeft = 0.0, nextMute = muteSeconds;
        float gain = 1.0f;
        bool watching = false, expectsOther = false;
    };
}
