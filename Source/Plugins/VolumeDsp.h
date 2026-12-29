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
#include <vector>

//==============================================================================
/**
    The Volume node's processing: a volume pedal, and an automatic swell.

    Curve shapes how the level follows the pedal, or the swell: its travel as it is (Linear),
    squared (Audio) or to the fourth power (Steep), leaving more of the loudness to the end.

    Pedal: Position sets the level, along Curve (on Audio halfway is -12 dB), from Min
    Volume at the heel (silence when Min Volume is off) to unity at the toe. It glides over 20 ms,
    so a pedal or a MIDI controller's steps don't zipper.

    Swell: each new note fades in from silence over Rise, a raised cosine shaped by Curve, as a player
    rolling the volume knob up after picking: the classic volume swell, without the hands. A note
    starts when the level, louder than Sensitivity, jumps 6 dB over its recent average. With Restart
    After Pause, a swell that has come up stays up until the sound has stopped (as below), so playing
    again, after a brief mute or over a ringing note, plays at full level. With Every Note, a new note
    restarts it, even over a note still ringing: it dips smoothly over
    20 ms to 20 dB down, not to silence, which would thump, and rises from there. A note in the first
    half of Rise, or within 0.2 s of the last one, joins the swell under way instead, so a strummed
    chord swells once rather than restarting on every string. Once
    the level has stayed 10 dB under Sensitivity for 80 ms, the swell fades to silence over 200 ms,
    ready for the next note. Notes quieter than Sensitivity stay silent. Position sets the level in
    Swell too, so an expression pedal stays the master volume.

    A new note's attack would arrive before the dip could turn it down, and clunk. So in Swell
    with Every Note the audio is delayed by 10 ms (lookahead), and the dip, 9 ms then, is over
    when the attack arrives.

    The detector takes the loudest channel, and every channel gets the same gain, so the stereo
    image holds. Switching off (active false) glides the gain to unity over 15 ms. No latency but
    that lookahead; no allocation in process().
*/
namespace VolumeDsp
{
constexpr double pi = 3.14159265358979323846;

enum Mode { pedal = 0, swell = 1 };
enum Taper { linear = 0, audio = 1, steep = 2 };
enum Restart { afterPause = 0, everyNote = 1 };

constexpr double minRiseSeconds = 0.05, maxRiseSeconds = 4.0;
constexpr double minSensitivityDb = -70.0, maxSensitivityDb = -10.0;
constexpr double minVolumeFloorDb = -60.0;      // Min Volume's lowest setting above Off

constexpr double glideSeconds = 0.02, bypassSeconds = 0.015;
constexpr double dipSeconds = 0.02, fallSeconds = 0.2, quietSeconds = 0.08, refractorySeconds = 0.06;
constexpr double strumSeconds = 0.2;            // a note this soon after the last one joins its swell
constexpr double onsetRatio = 2.0;              // 6 dB over the recent average
constexpr double closeRatio = 0.31622776601683794;   // the swell fades 10 dB under Sensitivity
constexpr double restartGain = 0.1;                   // a restart dips to 20 dB down
constexpr double lookaheadSeconds = 0.01;             // the latency of Every Note
constexpr double lookaheadDipSeconds = 0.009;         // the dip then: over before the attack arrives
constexpr double delayDipSeconds = 0.005;             // to silence and back, as the delay comes or goes
constexpr double fastReleaseSeconds = 0.015, averageSeconds = 0.08;

struct Controls
{
    int mode = pedal;
    int curve = audio;
    int restart = afterPause;
    double position = 1.0;          // 0 heel .. 1 toe
    double minVolumeDb = -1000.0;   // at or below minVolumeFloorDb - 1: Off (silence at the heel)
    double riseSeconds = 0.6;
    double sensitivityDb = -45.0;
    bool active = true;
};

/** The delay through the node: the lookahead of Swell's Every Note, unless it's bypassed. */
inline int latencySamples (double sampleRate, const Controls& c) noexcept
{
    return c.active && c.mode == swell && c.restart == everyNote ? (int) std::lround (lookaheadSeconds * sampleRate) : 0;
}

/** A share of the travel, 0..1, as a gain along the curve. */
inline double shaped (double x, int curve) noexcept
{
    return curve == linear ? x : curve == steep ? x * x * x * x : x * x;
}

/** The pedal's level for a position: along the curve, from Min Volume up to unity. */
inline double pedalGain (double position, double minVolumeDb, int curve = audio) noexcept
{
    const double p = std::clamp (position, 0.0, 1.0);
    const double floor = minVolumeDb < minVolumeFloorDb - 0.5 ? 0.0 : std::pow (10.0, std::min (0.0, minVolumeDb) / 20.0);
    return floor + (1.0 - floor) * shaped (p, curve);
}

//==============================================================================
class Volume
{
public:
    void setControls (const Controls& c) noexcept    { controls = c; }

    void prepare (double newSampleRate, int numChannels = 2)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        glideCoefficient = coefficient (glideSeconds);
        bypassStep = 1.0 / (bypassSeconds * sampleRate);
        fastRelease = std::exp (-1.0 / (fastReleaseSeconds * sampleRate));
        averageCoefficient = coefficient (averageSeconds);
        fallStep = 1.0 / (fallSeconds * sampleRate);
        quietLimit = (int) (quietSeconds * sampleRate);
        refractoryLimit = (int) (refractorySeconds * sampleRate);
        strumLimit = (int) (strumSeconds * sampleRate);
        const auto maxDelay = (size_t) std::lround (lookaheadSeconds * sampleRate);
        delays.assign ((size_t) std::max (1, numChannels), std::vector<float> (maxDelay + 1, 0.0f));
        reset();
    }

    void reset() noexcept
    {
        level = pedalGain (controls.position, controls.minVolumeDb, controls.curve);
        bypass = controls.active ? 0.0 : 1.0;
        fast = average = 0.0;
        stage = controls.mode == swell ? Stage::silent : Stage::open;
        swellGain = controls.mode == swell ? 0.0 : 1.0;
        progress = dipProgress = riseFrom = dipFrom = 0.0;
        quiet = refractory = sinceOnset = sinceStart = 0;
        armed = true;
        gainNow = (float) total();
        delay = latencySamples (sampleRate, controls);
        delayDip = 1.0;
        clearDelays();
    }

    /** Processes in place: every channel gets the same gain. */
    void process (float* const* channels, int numChannels, int numSamples) noexcept
    {
        // A NaN or infinity let in would stay in the filters for good: silence instead
        for (int c = 0; c < numChannels; ++c)
            for (int n = 0; n < numSamples; ++n)
                if (! std::isfinite (channels[c][n]))
                    channels[c][n] = 0.0f;

        const double target = pedalGain (controls.position, controls.minVolumeDb, controls.curve);
        const double threshold = std::pow (10.0, std::clamp (controls.sensitivityDb, minSensitivityDb, maxSensitivityDb) / 20.0);
        const double riseStep = 1.0 / (std::clamp (controls.riseSeconds, minRiseSeconds, maxRiseSeconds) * sampleRate);
        const bool swelling = controls.mode == swell;
        // A change of delay dips to silence, as the sound jumps in time
        const int wanted = latencySamples (sampleRate, controls);
        const double delayDipStep = 1.0 / (delayDipSeconds * sampleRate);
        const double dipStep = 1.0 / ((delay > 0 ? lookaheadDipSeconds : dipSeconds) * sampleRate);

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
                detect ((double) peak, threshold, riseStep, dipStep);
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

            if (delay != wanted)
            {
                delayDip = std::max (0.0, delayDip - delayDipStep);
                if (delayDip <= 0.0)
                    delay = wanted;
            }
            else if (delayDip < 1.0)
                delayDip = std::min (1.0, delayDip + delayDipStep);

            // The delays are always fed, so there's sound in them as soon as they're used
            const auto g = (float) total();
            const auto heard = g * (float) delayDip;
            const int size = (int) delays[0].size();
            const auto read = (size_t) (position >= delay ? position - delay : position - delay + size);
            for (int c = 0; c < numChannels; ++c)
            {
                if (c < (int) delays.size())
                {
                    auto& ring = delays[(size_t) c];
                    ring[(size_t) position] = channels[c][n];
                    channels[c][n] = ring[read];
                }
                channels[c][n] *= heard;
            }
            if (++position >= size)
                position = 0;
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

    void clearDelays() noexcept
    {
        for (auto& d : delays)
            std::fill (d.begin(), d.end(), 0.0f);
        position = 0;
    }

    void detect (double peak, double threshold, double riseStep, double dipStep) noexcept
    {
        fast = std::max (peak, fast * fastRelease);
        average += averageCoefficient * (fast - average);
        const bool loud = fast > threshold;

        if (refractory > 0)
            --refractory;
        else if (! armed && (fast < 1.4 * average || ! loud))
            armed = true;

        if (sinceOnset < strumLimit)
            ++sinceOnset;
        const auto halfRise = (int) (0.5 / riseStep);
        if (sinceStart < halfRise)
            ++sinceStart;
        if (armed && loud && fast > onsetRatio * average)
        {
            armed = false;
            refractory = refractoryLimit;
            quiet = 0;
            // A new note: from silence it rises at once; over a sounding one it dips first. With
            // Restart After Pause, one while the swell is up or rising joins it; with Every Note only
            // one in the first half of Rise, or close behind the last (the next strings of a strummed
            // chord).
            const bool joins = (stage == Stage::dipping || stage == Stage::rising || stage == Stage::held)
                                && (controls.restart == afterPause || sinceStart < halfRise || sinceOnset < strumLimit);
            sinceOnset = 0;
            if (! joins)
            {
                progress = 0.0;
                sinceStart = 0;
                dipFrom = swellGain;
                dipProgress = 0.0;
                riseFrom = std::min (swellGain, restartGain);
                stage = swellGain > 0.0 ? Stage::dipping : Stage::rising;
            }
        }

        quiet = fast > threshold * closeRatio ? 0 : quiet + 1;
        if (quiet > quietLimit && stage != Stage::silent)
            stage = Stage::falling;

        switch (stage)
        {
            case Stage::dipping:
                dipProgress = std::min (1.0, dipProgress + dipStep);
                swellGain = riseFrom + (dipFrom - riseFrom) * (0.5 + 0.5 * std::cos (pi * dipProgress));
                if (dipProgress >= 1.0)
                    stage = Stage::rising;
                break;

            case Stage::rising:
                progress = std::min (1.0, progress + riseStep);
                swellGain = riseFrom + (1.0 - riseFrom) * shaped (0.5 - 0.5 * std::cos (pi * progress), controls.curve);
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
    double fallStep = 0.0004;
    std::vector<std::vector<float>> delays;     // the lookahead's, per channel
    int delay = 0, position = 0;
    double delayDip = 1.0;                      // 0 while the delay changes
    int quietLimit = 3840, refractoryLimit = 2880, strumLimit = 9600, sinceOnset = 0, sinceStart = 0;

    double level = 1.0, bypass = 0.0, fast = 0.0, average = 0.0, swellGain = 1.0, progress = 0.0;
    double dipProgress = 0.0, dipFrom = 0.0, riseFrom = 0.0;
    Stage stage = Stage::open;
    int quiet = 0, refractory = 0;
    bool armed = true;
    float gainNow = 1.0f;
};

} // namespace VolumeDsp
