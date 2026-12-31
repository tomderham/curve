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
#include "AveragedTanh.h"
#include "SaturationDsp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

//==============================================================================
/**
    The Rotary node's processing: a rotating-speaker cabinet with its tube amp, heard by two
    microphones.

    - Horn & Drum: a two-way organ cabinet. A crossover at 800 Hz feeds a spinning horn and a woofer
      firing into a spinning drum. Each has its own motors, so they turn at different speeds and take
      different times to change.
    - Drum: a guitarist's cabinet, one speaker firing into one drum. Its amp and speaker can be left
      out, so that a cabinet's impulse response, before or after it, takes their place.

    The horn is worked out from where its mouth is: a direct path to each microphone and one off each
    of the cabinet's walls and its top, each with its own delay (so its own Doppler), and a level and
    a brightness that follow how far the mouth is turned from it. Some of the sound leaks from the
    horn's base and doesn't move. The drum mostly changes the level and the brightness.

    Speeds and times are a current two-speed cabinet's, from its manual; the single drum's speeds are
    as published, and its times are estimated. How much quieter and darker the horn is turned away is
    approximated from published measurements; the speakers' ranges, the reflections' levels and the
    drum's depth are estimates.

    No latency: the shortest path's delay is taken off. No allocation after prepare().
*/
namespace RotaryDsp
{
using SaturationDsp::Smoothed;
using SaturationDsp::finiteOrZero;
using SaturationDsp::gainFor;
using SaturationDsp::pi;

enum Model { hornAndDrum = 0, drumOnly = 1 };

/** How a rotor turns: its two speeds in rpm, and how long it takes from one to the other. */
struct RotorSpec
{
    double slowRpm, fastRpm, riseSeconds, fallSeconds;
};

constexpr RotorSpec hornSpec { 44.0, 402.0, 1.8, 2.4 };
constexpr RotorSpec drumSpec { 42.0, 372.0, 7.0, 5.5 };
constexpr RotorSpec soloDrumSpec { 40.0, 340.0, 2.0, 2.5 };     // a light foam drum, on its own

constexpr double speedOfSound = 343.0;
constexpr double hornRadius = 0.19;                             // the mouth, from the axis (m)
constexpr double cabinetHalfWidth = 0.37, cabinetHalfDepth = 0.26, topHeight = 0.15;
constexpr double crossoverHz = 800.0;

struct Controls
{
    bool active = true;
    int model = hornAndDrum;
    bool speaker = true;                    // the single drum's own amp and speaker
    bool fast = false, brake = false;
    double drive = 0.2;                     // 0 to 1
    double slowTrim = 1.0, fastTrim = 1.0;  // of the cabinet's own speeds
    double acceleration = 1.0;              // of its own rates of change
    double balance = 0.0;                   // -1, all drum, to 1, all horn; 12 dB apart at the ends
    double distance = 0.8;                  // the microphones, from the cabinet (m)
    double width = 0.7;                     // 0 mono, 1 the microphones on opposite sides
};

//==============================================================================
/** A rotor's angle and speed. The speed runs at a steady rate towards its target and eases into it
    over the last fifth of the change; it's within 2% of it after the cabinet's time. */
struct Rotor
{
    double angle = 0.0, rpm = 0.0;

    void step (const RotorSpec& spec, double target, double acceleration, double seconds) noexcept
    {
        constexpr double easing = 0.2, timeInRates = (1.0 - easing) + 2.302585 * easing;    // ln (0.2 / 0.02)
        const double span = spec.fastRpm - spec.slowRpm;
        const double time = (target > rpm ? spec.riseSeconds : spec.fallSeconds) / std::max (0.01, acceleration);
        const double rate = timeInRates * span / time;                                      // rpm a second
        const double gap = target - rpm;
        const double move = rate * seconds * std::clamp (gap / (easing * span), -1.0, 1.0);
        rpm += std::abs (move) >= std::abs (gap) ? gap : move;
        if (std::abs (target - rpm) < 0.01)
            rpm = target;

        angle += rpm / 60.0 * 2.0 * pi * seconds;
        if (angle >= 2.0 * pi)
            angle -= 2.0 * pi * std::floor (angle / (2.0 * pi));
    }
};

//==============================================================================
/** The cabinet's amp: a push-pull tube stage that rounds off evenly, at twice the sample rate
    and averaged between samples (AveragedTanh), so little of what it adds folds back. A
    steady sound of about referencePeak keeps its level whatever Drive is. */
class Amp
{
public:
    void prepare (double newSampleRate)
    {
        smoothing = SaturationDsp::smoothingFor (0.03, newSampleRate);
        input.setHighPass (45.0, 0.707, newSampleRate);
        output.setHighPass (20.0, 0.707, newSampleRate);
        reset();
    }

    void reset() noexcept
    {
        pre.snap();
        post.snap();
        input.reset();
        output.reset();
        oversampler.reset();
        shaper.reset (bias);
    }

    void setDrive (double drive) noexcept
    {
        const double amount = std::clamp (drive, 0.0, 1.0);
        pre.target = gainFor (minDriveDb + (maxDriveDb - minDriveDb) * amount);
        post.target = referencePeak / curve (pre.target * referencePeak);
    }

    double process (double x) noexcept
    {
        pre.step (smoothing);
        post.step (smoothing);
        double fast[2];
        oversampler.up (input.process (x), fast);
        for (auto& v : fast)
            v = (shaper.process (pre.current * v + bias) - centre()) / slope();
        return output.process (oversampler.down (fast)) * post.current;
    }

private:
    // A little off centre, for some second harmonic
    static constexpr double bias = 0.12, minDriveDb = -14.0, maxDriveDb = 30.0, referencePeak = 0.16;

    static double curve (double x) noexcept
    {
        return (std::tanh (x + bias) - centre()) / slope();
    }

    static double centre() noexcept    { static const double c = std::tanh (bias); return c; }
    static double slope() noexcept     { static const double s = 1.0 - centre() * centre(); return s; }

    SaturationDsp::Oversampler<2> oversampler;
    AveragedTanh shaper;
    SaturationDsp::Biquad input, output;
    Smoothed pre, post;
    double smoothing = 0.0;
};

//==============================================================================
/** A delay read between samples, for paths whose length changes. */
class Line
{
public:
    void prepare (double seconds, double sampleRate)
    {
        size_t size = 64;
        while ((double) size < seconds * sampleRate + 8.0)
            size *= 2;
        data.assign (size, 0.0f);
        mask = size - 1;
        write = 0;
    }

    void clear() noexcept { std::fill (data.begin(), data.end(), 0.0f); }

    void push (double x) noexcept
    {
        write = (write + 1) & mask;
        data[write] = (float) x;
    }

    /** What went in `delay` samples ago, at least 1 (a cubic through the four samples around it). */
    double read (double delay) const noexcept
    {
        const auto whole = (size_t) delay;
        const double t = delay - (double) whole;
        const double a = data[(write - whole + 1) & mask], b = data[(write - whole) & mask],
                     c = data[(write - whole - 1) & mask], d = data[(write - whole - 2) & mask];
        const double c1 = c - a / 3.0 - b / 2.0 - d / 6.0, c2 = (a + c) / 2.0 - b, c3 = (d - a) / 6.0 + (b - c) / 2.0;
        return ((c3 * t + c2) * t + c1) * t + b;
    }

    double longest() const noexcept { return (double) data.size() - 4.0; }

private:
    std::vector<float> data;
    size_t mask = 0, write = 0;
};

/** A value worked out now and then, and run in a straight line in between. */
struct Ramp
{
    double value = 0.0, slope = 0.0;
    void set (double v) noexcept                    { value = v; slope = 0.0; }
    void aim (double target, double steps) noexcept { slope = (target - value) / steps; }
    double next() noexcept                          { return value += slope; }
};

/** One way from a source to a microphone: its delay, its level and a gentle low-pass. */
struct Path
{
    Ramp delay, gain, brightness;
    double lowPass = 0.0;

    double process (const Line& line) noexcept
    {
        lowPass += brightness.next() * (line.read (delay.next()) - lowPass);
        return gain.next() * lowPass;
    }
};

//==============================================================================
class Rotary
{
public:
    static constexpr int numMicrophones = 2, numHornPaths = 6;

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        amp.prepare (sampleRate);
        hornLine.prepare (0.012, sampleRate);
        drumLine.prepare (0.012, sampleRate);
        glide = 1.0 - std::exp (-interval / (0.05 * sampleRate));
        fadeStep = 1.0 / (0.015 * sampleRate);

        // The crossover, summing flat. The cabinet's is 12 dB/oct, but its horn falls off below 1 kHz
        // by itself, so the two overlap about as little as with 24 dB/oct
        for (auto& f : crossLow)
            f.setLowPass (crossoverHz, 0.7071, sampleRate);
        for (auto& f : crossHigh)
            f.setHighPass (crossoverHz, 0.7071, sampleRate);
        // The horn's driver gives out above about 7 kHz; the single drum's speaker sooner
        hornDriver.setLowPass (7000.0, 0.8, sampleRate);
        soloSpeaker.setLowPass (5000.0, 0.8, sampleRate);
        soloLows.setHighPass (90.0, 0.707, sampleRate);
        drumSplit = 1.0 - std::exp (-2.0 * pi * drumSplitHz / sampleRate);
        reset();
    }

    void setControls (const Controls& c) noexcept
    {
        target = c;
        amp.setDrive (c.drive);
    }

    /** Silences it, and sets the rotors at the speed they're set to. */
    void reset() noexcept
    {
        horn.rpm = targetRpm (hornSpec);
        drum.rpm = targetRpm (drumSpecNow());
        model = target.model;
        speaker = target.speaker;
        modelMix = 1.0;
        wet = target.active ? 1.0 : 0.0;
        silence();
    }

    /** Stereo in place; the amp hears the two sides' average. */
    void process (float* left, float* right, int numSamples) noexcept
    {
        for (int n = 0; n < numSamples; ++n)
        {
            if (--untilUpdate <= 0)
            {
                untilUpdate = interval;
                turn();
                if (awake)
                    aim();
            }

            const double inLeft = finiteOrZero (left[n]), inRight = finiteOrZero (right[n]);
            const double goal = target.active ? 1.0 : 0.0;
            wet = goal > wet ? std::min (goal, wet + fadeStep) : std::max (goal, wet - fadeStep);

            const double in = 0.5 * (inLeft + inRight);
            const bool wanted = wet > 0.0 || target.active;
            if (wanted && std::abs (in) > quiet)
            {
                heldAwake = (int) (0.25 * sampleRate);
                if (! awake)
                    wake();
            }
            else if (awake && (! wanted || --heldAwake <= 0))
            {
                awake = false;
                silence();
            }

            double out[numMicrophones] {};
            if (awake)
                render (in, out);

            left[n] = (float) (inLeft + wet * (out[0] - inLeft));
            right[n] = (float) (inRight + wet * (out[1] - inRight));
        }
    }

    /** The speeds now, for the window; the horn's is 0 with a drum alone. */
    double hornRpm() const noexcept { return target.model == drumOnly ? 0.0 : horn.rpm; }
    double drumRpm() const noexcept { return drum.rpm; }

    bool isAwake() const noexcept { return awake; }

    /** For the tests: the horn heard straight, without the reflections, the leak or the drum. */
    void setDirectOnly (bool shouldBe) noexcept { directOnly = shouldBe; }

    /** For the tests: the crossover's two sides together, without the rotors. */
    double crossoverSum (double x) noexcept { return lows (x) + highs (x); }

private:
    static constexpr int interval = 16;
    static constexpr double quiet = 1.0e-6, drumSplitHz = 220.0, margin = 2.0;     // margin: samples, for the cubic

    /** The horn's mouth, seen in a wall: turned over, and moved to behind it. */
    struct Image { double turnX, turnY, x, y, z, level; };

    static const std::array<Image, numHornPaths>& images() noexcept
    {
        // The front is open; the sides are louvred, so they reflect less than the back; then a corner and the top
        static const std::array<Image, numHornPaths> list { {
            {  1.0,  1.0, 0.0, 0.0, 0.0, 1.0 },
            {  1.0, -1.0, 0.0, -2.0 * cabinetHalfDepth, 0.0, 0.075 },
            { -1.0,  1.0, -2.0 * cabinetHalfWidth, 0.0, 0.0, 0.055 },
            { -1.0,  1.0, 2.0 * cabinetHalfWidth, 0.0, 0.0, 0.045 },
            { -1.0, -1.0, -2.0 * cabinetHalfWidth, -2.0 * cabinetHalfDepth, 0.0, 0.027 },
            {  1.0,  1.0, 0.0, 0.0, 2.0 * topHeight, 0.057 } } };
        return list;
    }

    struct Reached { double metres, level, brightnessHz; };

    /** From the horn at an angle, by one image, to a microphone. */
    static Reached reach (const Image& image, double angle, double micX, double micY, double micDistance) noexcept
    {
        const double c = std::cos (angle), s = std::sin (angle);
        const double hornX = image.turnX * hornRadius * c + image.x, hornY = image.turnY * hornRadius * s + image.y;
        const double dx = micX - hornX, dy = micY - hornY;
        const double metres = std::sqrt (dx * dx + dy * dy + image.z * image.z);
        const double facing = (dx * image.turnX * c + dy * image.turnY * s) / std::max (metres, 1.0e-3);    // 1 towards it, -1 away
        const double turned = 0.5 * (1.0 - facing);
        return { metres, image.level * micDistance / std::max (metres, 0.05) * std::pow (10.0, -turnedDb / 20.0 * turned),
                 frontHz * std::pow (behindHz / frontHz, turned) };
    }

    // Brings each cabinet to about the input's level, measured with pink noise: the speakers and the
    // crossover lose some
    static constexpr double cabinetTrim = 1.27, soloTrim = 1.40, bareTrim = 1.0;
    // Little changes with the horn's direction, and the reflections are faint: on its own, outside the
    // cabinet, a horn measures more directional, but with that and louder reflections the highs flutter
    // many times a turn, where they should sway once
    static constexpr double turnedDb = 1.5, frontHz = 14000.0, behindHz = 12000.0, leak = 0.10;
    // The drum's opening, turned away: estimates
    static constexpr double drumDb = 8.0, soloDrumDb = 5.0;

    double targetRpm (const RotorSpec& spec) const noexcept
    {
        if (target.brake)
            return 0.0;
        return target.fast ? spec.fastRpm * target.fastTrim : spec.slowRpm * target.slowTrim;
    }

    const RotorSpec& drumSpecNow() const noexcept { return target.model == drumOnly ? soloDrumSpec : drumSpec; }

    void turn() noexcept
    {
        const double seconds = interval / sampleRate;
        horn.step (hornSpec, targetRpm (hornSpec), target.acceleration, seconds);
        drum.step (drumSpecNow(), targetRpm (drumSpecNow()), target.acceleration, seconds);
    }

    /** Whether the drum is on its own, without the amp and the speaker. */
    bool isBare() const noexcept { return model == drumOnly && ! speaker; }

    void silence() noexcept
    {
        amp.reset();
        hornLine.clear();
        drumLine.clear();
        for (auto* f : { &crossLow[0], &crossLow[1], &crossHigh[0], &crossHigh[1], &hornDriver, &soloSpeaker, &soloLows })
            f->reset();
        for (auto& mic : microphones)
            mic = {};
    }

    void wake() noexcept
    {
        awake = true;
        model = target.model;
        speaker = target.speaker;
        modelMix = 1.0;
        distance = target.distance;
        width = target.width;
        balance = target.balance;
        levelledAt = -1.0;
        aim();
        for (auto& mic : microphones)
        {
            for (auto& p : mic.horn)
                land (p);
            land (mic.drum);
            for (auto* r : { &mic.drumLow, &mic.hornLevel, &mic.drumLevel })
                r->set (r->value + interval * r->slope);
        }
    }

    /** The horn joins the drum: with nothing of what it last played, and its paths where it is now. */
    void startHorn() noexcept
    {
        hornLine.clear();
        for (auto* f : { &crossLow[0], &crossLow[1], &crossHigh[0], &crossHigh[1], &hornDriver })
            f->reset();
        for (auto& mic : microphones)
            for (auto& p : mic.horn)
                p = {};
        aim();
        for (auto& mic : microphones)
        {
            for (auto& p : mic.horn)
                land (p);
            mic.hornLevel.set (mic.hornLevel.value + interval * mic.hornLevel.slope);
        }
    }

    static void land (Path& p) noexcept
    {
        for (auto* r : { &p.delay, &p.gain, &p.brightness })
            r->set (r->value + interval * r->slope);
    }

    /** Works out every path for where the rotors are now, to be reached over the next interval. */
    void aim() noexcept
    {
        distance += glide * (target.distance - distance);
        width += glide * (target.width - width);
        balance += glide * (target.balance - balance);

        const double toAxis = cabinetHalfDepth + distance;
        if (std::abs (distance - levelledAt) > 1.0e-4)
            levelHorn (toAxis);

        const double toSamples = sampleRate / speedOfSound, nearest = toAxis - hornRadius;
        const auto lowPassFor = [this] (double hz) { return 1.0 - std::exp (-2.0 * pi * std::min (hz, 0.45 * sampleRate) / sampleRate); };
        const bool solo = model == drumOnly;
        for (int m = 0; m < numMicrophones; ++m)
        {
            auto& mic = microphones[(size_t) m];
            const double around = (m == 0 ? -0.5 : 0.5) * pi * width;       // from straight in front
            const double micX = toAxis * std::sin (around), micY = toAxis * std::cos (around);

            if (! solo)
                for (size_t i = 0; i < numHornPaths; ++i)
                {
                    const auto r = reach (images()[i], horn.angle, micX, micY, toAxis);
                    auto& p = mic.horn[i];
                    p.delay.aim (std::clamp ((r.metres - nearest) * toSamples + margin, margin, hornLine.longest()), interval);
                    p.gain.aim (directOnly && i > 0 ? 0.0 : r.level * hornLevel, interval);
                    p.brightness.aim (lowPassFor (r.brightnessHz), interval);
                }

            // The drum turns the other way. Its opening swings the level of what's above the lowest
            // notes, whose waves are too long to be aimed, and the brightness with it
            const double facing = std::cos (-drum.angle - (0.5 * pi - around)), turned = 0.5 * (1.0 - facing);
            const double depthDb = solo ? soloDrumDb : drumDb, radius = solo ? 0.18 : 0.16;
            mic.drum.delay.aim (radius * (1.0 - facing) * toSamples + margin, interval);
            mic.drum.gain.aim (std::pow (10.0, -depthDb / 20.0 * turned) * drumMakeup (depthDb), interval);
            mic.drum.brightness.aim (lowPassFor (solo ? 9000.0 * std::pow (0.6, turned) : 6000.0 * std::pow (0.5, turned)), interval);
            mic.drumLow.aim (1.0 + 0.05 * facing, interval);

            mic.hornLevel.aim (solo ? 0.0 : cabinetTrim * gainFor (6.0 * balance), interval);
            mic.drumLevel.aim (directOnly ? 0.0 : solo ? (speaker ? soloTrim : bareTrim) : cabinetTrim * gainFor (-6.0 * balance), interval);
        }
    }

    /** What keeps the drum's level over a turn, on average (its power), whatever its depth. */
    static double drumMakeup (double depthDb) noexcept
    {
        // The mean of 10^(-depth/10 t) over a turn, t = (1 - cos) / 2, is exp (-a/2) I0 (a/2)
        const double a = depthDb / 10.0 * 2.302585 * 0.5, q = a * a / 4.0;
        const double bessel = 1.0 + q * (1.0 + q / 4.0 * (1.0 + q / 9.0 * (1.0 + q / 16.0)));
        return 1.0 / std::sqrt (std::exp (-a) * bessel);
    }

    /** The same for the horn: its paths' power over a turn, from the microphones' distance. */
    void levelHorn (double toAxis) noexcept
    {
        levelledAt = distance;
        constexpr int steps = 24;
        double power = 0.0;
        for (int i = 0; i < steps; ++i)
            for (const auto& image : images())
            {
                const double level = reach (image, 2.0 * pi * i / steps, 0.0, toAxis, toAxis).level;
                power += level * level / steps;
            }
        hornLevel = 1.0 / std::sqrt (power + leak * leak);
    }

    double lows (double x) noexcept     { return crossLow[1].process (crossLow[0].process (x)); }
    double highs (double x) noexcept    { return crossHigh[1].process (crossHigh[0].process (x)); }

    void render (double in, double* out) noexcept
    {
        // Switching models, or the single drum's speaker, dips to silence and back
        if (model != target.model || (model == drumOnly && speaker != target.speaker))
        {
            modelMix -= fadeStep;
            if (modelMix <= 0.0)
            {
                if (isBare())
                {
                    // They've been standing still
                    amp.reset();
                    soloSpeaker.reset();
                    soloLows.reset();
                }
                const bool hornStarts = model == drumOnly && target.model != drumOnly;
                model = target.model;
                speaker = target.speaker;
                modelMix = 0.0;
                if (hornStarts)
                    startHorn();
            }
        }
        else if (modelMix < 1.0)
        {
            modelMix = std::min (1.0, modelMix + fadeStep);
        }

        const bool solo = model == drumOnly;
        const double driven = isBare() ? in : amp.process (in);
        double leaked = 0.0;
        if (isBare())
        {
            drumLine.push (in);
        }
        else if (solo)
        {
            drumLine.push (soloLows.process (soloSpeaker.process (driven)));
        }
        else
        {
            drumLine.push (lows (driven));
            leaked = hornDriver.process (highs (driven));
            hornLine.push (leaked);
            leaked *= directOnly ? 0.0 : leak * hornLevel;
        }

        for (int m = 0; m < numMicrophones; ++m)
        {
            auto& mic = microphones[(size_t) m];
            double hornSum = 0.0;
            if (! solo)
            {
                hornSum = leaked;
                for (auto& p : mic.horn)
                    hornSum += p.process (hornLine);
            }

            const double low = mic.split += drumSplit * (drumLine.read (margin) - mic.split);
            auto& d = mic.drum;
            const double moved = d.brightness.next() * (drumLine.read (d.delay.next()) - d.lowPass);
            d.lowPass += moved;
            mic.movedSplit += drumSplit * (d.lowPass - mic.movedSplit);
            const double drumSum = low * mic.drumLow.next() + (d.lowPass - mic.movedSplit) * d.gain.next();

            out[m] = modelMix * (hornSum * mic.hornLevel.next() + drumSum * mic.drumLevel.next());
        }
    }

    struct Microphone
    {
        std::array<Path, numHornPaths> horn;
        Path drum;
        Ramp drumLow, hornLevel, drumLevel;
        double split = 0.0, movedSplit = 0.0;
    };

    Controls target;
    double sampleRate = 48000.0;
    Amp amp;
    Rotor horn, drum;
    Line hornLine, drumLine;
    std::array<SaturationDsp::Biquad, 2> crossLow, crossHigh;
    SaturationDsp::Biquad hornDriver, soloSpeaker, soloLows;
    std::array<Microphone, numMicrophones> microphones;
    int model = hornAndDrum, untilUpdate = 0, heldAwake = 0;
    double modelMix = 1.0, wet = 1.0, fadeStep = 0.0, glide = 0.0, drumSplit = 0.0;
    double distance = 0.8, width = 0.7, balance = 0.0, hornLevel = 1.0, levelledAt = -1.0;
    bool speaker = true, awake = false, directOnly = false;
};

} // namespace RotaryDsp
