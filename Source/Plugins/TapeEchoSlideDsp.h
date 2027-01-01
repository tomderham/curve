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

#include "ModulationDsp.h"
#include "TapeEchoDsp.h"

//==============================================================================
/**
    The Tape Echo's second machine: a solid-state 1970s tape echo with one playback head at a fixed
    place and a record head on a slide. The tape runs at one speed; sliding the record head sets the
    delay. Component by component, in volts.

    - Input: a JFET stage, solved with its square law; its drain feeds the dry leg and the record
      path. Bright adds the capacitor across its source resistor that the earliest units have,
      which lifts the highs of the dry and the echo.
    - Record: Record Level and what Sustain returns meet at a two-transistor amp with a treble lift,
      which drives the record head until its last transistor cuts off.
    - Tape: biased, so a curve without memory (SaturationDsp::TapeCurve), set by the head maker's
      figures: 75 uA rms in the record head is 12 dB under saturation, with 2% distortion.
    - Transport: each sample is recorded at a position on the tape, the playback head's plus the
      record head's distance from it. So the delay, the pitch's bend as the head slides, and wow and
      flutter come from one rule. Slid towards the playback head faster than the tape runs, the
      record head goes back over what it recorded last, and records over it.
    - Playback: the head maker's published response (constant record current, bias at its peak), as a
      differentiator and a minimum-phase FIR, then a two-transistor amp with its de-emphasis, whose
      swing is limited. Sustain returns some of it to the record amp.
    - Output: Echo Volume grounds one or the other of two legs, so it fades from dry to echo.

    What the sources don't give, and is estimated: the FET's saturation current, the amps' knees, the
    machine's low-frequency head bump (as published for the head, not this machine) and how quickly a
    hand slides the head.
*/
namespace TapeEchoDsp
{
namespace Slide
{
using SaturationDsp::TapeCurve;

//==============================================================================
// The transport

constexpr double tapeSpeed = 8.0 * 0.0254;           // m/s
constexpr double shortestDelay = 0.080, longestDelay = 0.800;          // s, the slide's ends
constexpr double syncShortestDelay = 0.040, syncLongestDelay = 2.0;    // Sync reaches past them

/** The knob's position (0-1) to the delay (s): along the slide, so linear. */
inline double delayFor (double position) noexcept
{
    return shortestDelay + std::clamp (position, 0.0, 1.0) * (longestDelay - shortestDelay);
}

/** Wow and flutter, as measured on such a machine: a slow drift, the pinch roller at 2.5 Hz with
    its second harmonic, and the capstan at 26 Hz. */
constexpr double pinchHz = 2.5, capstanHz = 26.0;

/** The total, rms, as a share of the speed: 0.3% (the maker's limit) at Tape Wear's default. */
inline double flutterFor (double wear) noexcept { return 0.0015 + 0.0075 * std::clamp (wear, 0.0, 1.0); }

/** The slide's own time constants: two in a row, as a hand moves it. */
constexpr double slideSeconds = 0.045;

//==============================================================================
// The input stage: a JFET with 22k at its drain and 3.3k at its source, on about 21 V

struct Fet
{
    static constexpr double idss = 5e-3;                  // an estimate, mid-range for the part
    static constexpr double restingSource = 1.1;          // V, as drawn
    static constexpr double sourceOhms = 3.3e3, drainOhms = 22e3;
    static constexpr double sourceFarads = 0.022e-6;      // Bright's
    static constexpr double maxCurrent = 0.8e-3;          // the drain down at the source

    static double pinchOff() noexcept
    {
        return restingSource / (1.0 - std::sqrt (restingSource / sourceOhms / idss));
    }

    static double transconductance() noexcept
    {
        return 2.0 * (restingSource / sourceOhms) / (pinchOff() - restingSource);
    }

    /** The drain current's change from rest (A) for a gate voltage: Id = K (vg - vs + Vp)^2, with
        the source at Id through its resistor and capacitor (trapezoidal), a quadratic in Id. */
    double process (double gate, double capConductance) noexcept
    {
        const double vp = pinchOff(), k = idss / (vp * vp);
        const double g = 1.0 / sourceOhms + capConductance;
        const double history = capConductance * capVolts + capCurrent;   // the capacitor's Norton current
        const double r = 1.0 / g, x = gate + vp - r * history;
        double id = 0.0;
        if (x > 0.0)
        {
            const double a = k * r;
            const double y = 2.0 * x / (1.0 + std::sqrt (1.0 + 4.0 * a * x));
            id = softLimit (k * y * y, maxCurrent, 0.85);
        }
        const double vs = r * (id + history);
        capCurrent = capConductance * vs - history;
        capVolts = vs;
        return id - restingSource / sourceOhms;
    }

    void reset() noexcept { capVolts = restingSource; capCurrent = 0.0; }

    double capVolts = restingSource, capCurrent = 0.0;
};

/** The gate: 0.047 uF and 100k from the jack, 100 pF and 1M to ground. */
constexpr double gateLowHz = 1.0 / (2.0 * pi * 1.1e6 * 0.047e-6);
constexpr double gateHighHz = 1.0 / (2.0 * pi * (100e3 * 1e6 / 1.1e6) * 100e-12);
constexpr double gateDivider = 1.0 / 1.1;

//==============================================================================
/**
    Everything between the FET's drain, the playback amp's output, the record head and the jack.
    The drain (behind 22k) drives the dry leg and, through Record Level's 500k and 47k with 2 nF
    across it, the record amp. Sustain's wiper returns the playback through 1.5 nF and 470k.
    The 2 nF: the schematic draws it from the top of the pot, but then the echo can't be set to the
    dry's level, as the manual says to. Across the 47k it can, and the first echo comes out flat.
*/
struct RecordNetwork
{
    enum Node { drain, dry, level, sum, base3, collector3, mid, base4, shunt, emitter4, trap, gyrator,
                sustain, feed, echoLeg, output, dryLeg, playback };
    static constexpr int nodes = 18;
    using Net = Network<nodes>;

    static constexpr double potOhms = 500e3;
    static constexpr double beta = 250.0, amps3 = 0.40e-3, amps4 = 0.77e-3, early = 80.0;

    /** What reaches the head: the last collector's 10k and its own output resistance share the
        current with it. The head's inductance is in the loss filter. */
    static constexpr double collectorOhms = 1.0 / (1.0 / 10e3 + amps4 / early);
    static constexpr double headOhms = 110.0;   // with the bias trap's coil
    static constexpr double headShare = collectorOhms / (collectorOhms + headOhms);

    RecordNetwork()
    {
        const auto bjt = [this] (int c, int b, int e, double ic)
        {
            const double gm = ic / thermalVoltage;
            net.resistor (b, e, beta / gm);
            net.transconductance (c, e, b, e, gm);
        };

        fet = net.source (drain, Fet::drainOhms);
        net.capacitor (drain, dry, 0.1e-6);
        levelTop = net.resistor (dry, level, 1.0);
        levelBottom = net.resistor (level, Net::ground, 1.0);
        net.resistor (level, sum, 47e3);
        net.capacitor (level, sum, 2e-9);

        net.capacitor (sum, base3, 0.1e-6);
        net.resistor (base3, Net::ground, 47e3);
        net.resistor (base3, collector3, 470e3);
        // The first transistor's emitter is held by 100 uF: taken as grounded
        const double gm3 = amps3 / thermalVoltage;
        net.resistor (base3, Net::ground, beta / gm3);
        net.transconductance (collector3, Net::ground, base3, Net::ground, gm3);
        net.resistor (collector3, Net::ground, 1.0 / (1.0 / 22e3 + amps3 / early));

        net.capacitor (collector3, mid, 0.1e-6);
        net.resistor (mid, base4, 22e3);
        net.capacitor (mid, base4, 2e-9);
        net.resistor (base4, Net::ground, 4.7e6);
        net.capacitor (base4, shunt, 0.33e-6);
        net.resistor (shunt, Net::ground, 10e3);

        bjt (Net::ground, base4, emitter4, amps4);
        net.resistor (emitter4, Net::ground, 2.2e3);
        net.capacitor (emitter4, trap, 3e-9);
        net.resistor (trap, Net::ground, 3.3e3);
        // 18 mH, as a gyrator: a current gm v(trap) charges C, whose voltage draws gm v(C)
        constexpr double g = 1e-3;
        net.transconductance (Net::ground, gyrator, trap, Net::ground, g);
        net.capacitor (gyrator, Net::ground, 18e-3 * g * g);
        net.transconductance (trap, Net::ground, gyrator, Net::ground, g);

        sustainTop = net.resistor (playback, sustain, 1.0);
        sustainBottom = net.resistor (sustain, Net::ground, 1.0);
        net.capacitor (sustain, Net::ground, 100e-12);
        net.capacitor (sustain, feed, 1.5e-9);
        net.resistor (feed, sum, 470e3);

        net.resistor (playback, echoLeg, 220e3);
        net.resistor (echoLeg, Net::ground, 100e3);
        net.capacitor (echoLeg, Net::ground, 470e-12);
        net.resistor (echoLeg, output, 100e3);
        volumeEcho = net.resistor (echoLeg, Net::ground, 1.0);
        volumeDry = net.resistor (dryLeg, Net::ground, 1.0);
        net.resistor (dryLeg, output, 100e3);
        net.resistor (dryLeg, dry, 100e3);
        net.resistor (output, Net::ground, 1e6);   // the next input

        echo = net.source (playback, 1.0);
        setControls (0.3, 0.4, 0.5);
    }

    /** Record Level, Sustain and Echo Volume: the pots' travel, 0 to 1 (see Controls for the knobs). */
    void setControls (double recordLevel, double sustainAmount, double echoVolume) noexcept
    {
        const auto pot = [this] (int top, int bottom, double a)
        {
            net.setResistor (top, std::max (1.0, (1.0 - a) * potOhms));
            net.setResistor (bottom, std::max (1.0, a * potOhms));
        };
        pot (levelTop, levelBottom, std::clamp (recordLevel, 0.0, 1.0));
        pot (sustainTop, sustainBottom, std::clamp (sustainAmount, 0.0, 1.0));
        pot (volumeDry, volumeEcho, std::clamp (echoVolume, 0.0, 1.0));
    }

    /** The record head's current (A), from the last transistor's base and emitter. */
    static double headCurrent (double baseVolts, double emitterVolts) noexcept
    {
        return -headShare * (amps4 / thermalVoltage) * (baseVolts - emitterVolts);
    }

    struct Response { std::complex<double> dry, output, head; };

    /** For 1 V behind the drain's 22k (fromFet), or at the playback amp's output. */
    Response transfer (double hz, bool fromFet) const
    {
        using C = std::complex<double>;
        const auto v = net.response (hz, { fromFet ? C (1.0) : C (0.0), fromFet ? C (0.0) : C (1.0) });
        return { v[dry], v[output], -headShare * (amps4 / thermalVoltage) * (v[base4] - v[emitter4]) };
    }

    Net net;
    int fet = 0, echo = 0, levelTop = 0, levelBottom = 0, sustainTop = 0, sustainBottom = 0, volumeEcho = 0, volumeDry = 0;
};

//==============================================================================
/** The playback amp: two transistors, with 3 nF and 18k from the second's collector back to 100
    ohms under the first's emitter: 55 dB at 1 kHz, falling by 6 dB per octave to 2.9 kHz. */
struct PlaybackNetwork
{
    enum Node { base1, collector1, emitter1, foot, rail, collector2, emitter2, network, output, head };
    static constexpr int nodes = 10;
    using Net = Network<nodes>;

    PlaybackNetwork()
    {
        constexpr double beta = 250.0, early = 80.0, amps1 = 0.57e-3, amps2 = 0.71e-3;
        const auto bjt = [this] (int c, int b, int e, double ic)
        {
            const double gm = ic / thermalVoltage;
            net.resistor (b, e, beta / gm);
            net.transconductance (c, e, b, e, gm);
            net.resistor (c, e, early / ic);
        };

        source = net.source (head, 395.0);
        net.capacitor (head, base1, 1e-6);
        bjt (collector1, base1, emitter1, amps1);
        net.resistor (collector1, rail, 22e3);
        net.resistor (rail, Net::ground, 10e3);
        net.capacitor (rail, Net::ground, 35e-6);
        net.resistor (emitter1, foot, 1e3);
        net.capacitor (emitter1, foot, 100e-6);
        net.resistor (foot, Net::ground, 100.0);
        bjt (collector2, collector1, emitter2, amps2);
        net.resistor (collector2, Net::ground, 10e3);
        net.resistor (emitter2, Net::ground, 3.3e3);
        net.capacitor (emitter2, Net::ground, 100e-6);
        net.resistor (base1, emitter2, 470e3);
        net.resistor (collector2, network, 18e3);
        net.capacitor (network, foot, 3e-9);
        net.capacitor (collector2, output, 0.02e-6);
        net.resistor (output, Net::ground, 94e3);   // Sustain, the sound-on-sound trimmer and the echo leg
    }

    double process (double headVolts) noexcept
    {
        net.setSource (source, headVolts);
        net.step();
        return net.voltage (output);
    }

    double gain (double hz) const { return std::abs (net.response (hz, { std::complex<double> (1.0) })[output]); }

    Net net;
    int source = 0;
};

/** The playback amp's swing (V peak): up until its transistor cuts off, down until it saturates. */
constexpr double playbackUp = 7.0, playbackDown = 11.0;

/** The record head's current (A peak): until the last transistor cuts off, and until it saturates. */
constexpr double recordCutOff = 0.77e-3, recordSaturation = 1.2e-3;

/** The record amp's gain over the solved circuit's, which the first transistor's own gain sets (the
    service manual says so), and the drawing doesn't give. By the manual's alignment the repeats
    fade with Sustain at 6 to 7 and hold at 7 to 8, and so does a unit heard: with this, they run
    away from about 7. */
constexpr double recordGain = 0.668;

//==============================================================================
// The heads and the tape

/** The head maker's figures: this record current (rms) gives this voltage at the playback head at
    1 kHz and 7.5 ips, 12 dB under the tape's saturation, with about 2% distortion. */
constexpr double referenceAmps = 75e-6, referenceHeadVolts = 3.4e-3;
constexpr double referenceSpeed = 7.5 * 0.0254;

/** The curve's argument per ampere: a third harmonic of 2% at the reference (it's q^2 / 60). */
inline double curvePerAmp() noexcept { return std::sqrt (60.0 * 0.02) / (referenceAmps * std::sqrt (2.0)); }

/** The highs saturate the tape sooner: 2 dB at 10 kHz, by the head maker's curves. A lift before the
    curve, and its inverse after it. */
constexpr double liftZeroHz = 12.5e3, liftPoleHz = 50e3;

/** The playback head's output for a constant record current, bias at its peak, 7.5 ips: read off the
    maker's figure, dB re 1 kHz. The standard head is 3 dB lower at 10 kHz (the maker's table). */
constexpr std::array<double, 14> headHz { 30, 50, 100, 200, 300, 500, 1000, 2000, 3000, 5000, 7000, 10000, 15000, 20000 };
constexpr std::array<double, 14> headDb { -25, -21, -17, -12.5, -9.5, -5.5, 0, 4.5, 5.5, 5, 3, 0, -5.5, -10 };

inline double headResponseDb (double hz) noexcept
{
    // The losses go by wavelength, so at another speed the curve moves along the frequencies; the
    // voltage follows the flux's rate of change, which doesn't
    const double f = std::max (hz, 1.0) * referenceSpeed / tapeSpeed;
    const double held = std::clamp (f, headHz.front(), 1e9);
    size_t i = 0;
    while (i + 2 < headHz.size() && held > headHz[i + 1])
        ++i;
    const double u = std::log (held / headHz[i]) / std::log (headHz[i + 1] / headHz[i]);
    double db = headDb[i] + u * (headDb[i + 1] - headDb[i]);
    if (f < headHz.front())
        db += 20.0 * std::log10 (f / headHz.front());
    return db - 3.0 * std::max (0.0, std::log10 (f / 1000.0)) + 20.0 * std::log10 (tapeSpeed / referenceSpeed);
}

/** Tape Wear's dulling (dB), as the other machine's. */
inline double wearLossDb (double hz, double wear) noexcept
{
    const double w = std::clamp (wear, 0.0, 1.0) * 8.0;
    const size_t i = std::min ((size_t) 7, (size_t) w);
    const double f = w - (double) i;
    return curveDb (wearDb[i], hz) + f * (curveDb (wearDb[i + 1], hz) - curveDb (wearDb[i], hz));
}

/** The record head's current falls as its inductance (with the trap's coil) nears the collector's
    resistance. */
inline double recordHeadDb (double hz) noexcept
{
    const double x = 2.0 * pi * hz * 68e-3 / (RecordNetwork::collectorOhms + RecordNetwork::headOhms);
    return -10.0 * std::log10 (1.0 + x * x);
}

/** The loss filters at each Tape Wear, for what follows a first difference of the tape's flux.
    Made once per sample rate and kept. */
struct SlideLosses
{
    static constexpr int wears = 9;
    int taps = 0;
    std::vector<double> kernels;

    static const SlideLosses& at (double sampleRate)
    {
        static std::mutex lock;
        static std::map<double, std::unique_ptr<SlideLosses>> made;
        const std::lock_guard<std::mutex> guard (lock);
        auto& losses = made[sampleRate];
        if (losses == nullptr)
            losses = std::make_unique<SlideLosses> (sampleRate);
        return *losses;
    }

    explicit SlideLosses (double sampleRate)
    {
        taps = std::max (16, (int) std::lround (64.0 * sampleRate / 44100.0));
        for (int w = 0; w < wears; ++w)
        {
            const auto fir = lossFir (taps, sampleRate, [&] (double hz)
            {
                const double f = std::max (hz, 5.0);
                const double difference = 2.0 * std::sin (pi * std::min (f, 0.499 * sampleRate) / sampleRate);
                return headResponseDb (f) + recordHeadDb (f) + wearLossDb (f, (double) w / (wears - 1)) - 20.0 * std::log10 (difference);
            });
            kernels.insert (kernels.end(), fir.begin(), fir.end());
        }
    }
};

//==============================================================================
/** The controls. Knobs are 0 to 1. The parts list and the inside view's numbers give the pots: Sustain
    is linear, Echo Volume and Record Level are audio taper. */
struct Controls
{
    double delay = 0.4;          // the slide's position
    double sustain = 0.45;
    double volume = 0.5;         // Echo Volume: dry to echo
    double recordLevel = 0.71;   // the echo as loud as the dry, as the manual sets it
    double wear = 0.2;
    bool bright = false;
    bool noise = false;
    double syncSeconds = 0.0;    // above 0: Sync's note
};

/** The output's gain: the dry passes at unity at 1 kHz at the default controls. */
inline double outputScale()
{
    static const double scale = []
    {
        RecordNetwork net;
        const Controls c;
        net.setControls (ModulationDsp::audioTaper (c.recordLevel), c.sustain, ModulationDsp::audioTaper (c.volume));
        const double gate = gateDivider / std::sqrt (1.0 + std::pow (1000.0 / gateHighHz, 2.0));
        const double gm = Fet::transconductance();
        return 1.0 / (gate * gm / (1.0 + gm * Fet::sourceOhms) * Fet::drainOhms * std::abs (net.transfer (1000.0, true).output));
    }();
    return scale;
}

//==============================================================================
class SlideEcho
{
public:
    static constexpr int controlInterval = 16;
    static constexpr double quietVolts = 1e-6;   // as the other machine's

    void prepare (double newSampleRate, int numChannels)
    {
        sampleRate = newSampleRate;
        controlRate = sampleRate / controlInterval;
        outputScale();
        losses = &SlideLosses::at (sampleRate);
        taps = losses->taps;
        kernel.assign ((size_t) taps, 0.0);
        smoothing = 1.0 - std::pow (1.0 - smoothingFor (0.02, sampleRate), (double) controlInterval);
        slideSmoothing = smoothingFor (slideSeconds, sampleRate);

        size_t size = 1;
        while ((double) size < sampleRate * (syncLongestDelay * 1.1 + 0.25))
            size <<= 1;
        mask = size - 1;
        positions.assign (size, 0.0);

        channels.clear();
        channels.resize ((size_t) std::max (1, numChannels));
        for (auto& ch : channels)
        {
            ch.tape.assign (size, 0.0);
            ch.history.assign ((size_t) (2 * taps), 0.0);
            ch.record.net.setTimeStep (1.0 / sampleRate);
            ch.play.net.setTimeStep (1.0 / sampleRate);
        }

        driftNorm = noiseNorm (1.0);
        roughNorm = noiseNorm (12.0);
        drift.setLowPass (1.0, 0.7071, controlRate);
        rough.setLowPass (12.0, 0.7071, controlRate);

        const double w = pi / (oversampling * sampleRate);
        const auto coefficient = [w] (double hz) { const double g = w * hz; return g / (1.0 + g); };
        liftZero = coefficient (liftZeroHz);
        liftPole = coefficient (liftPoleHz);
        gateHigh = 1.0 - std::exp (-2.0 * pi * gateHighHz / sampleRate);
        fetCap = 2.0 * Fet::sourceFarads * sampleRate;
        reset();
    }

    void reset()
    {
        applyTargets();
        for (auto* s : smoothedControls())
            s->snap();
        bright = target.bright ? 1.0 : 0.0;
        distance = slideStage = targetDistance();

        // Blank tape, as if it had been running for as long as the delay. The buffers aren't cleared, nor
        // the positions filled before the playback head (megabytes, on the audio thread as it's switched
        // back on): what's before blank isn't read, nor the positions there, as the head only goes on
        position = 0.0;
        written = 2 * (mask + 1);
        blank = written;
        const double step = tapeSpeed / sampleRate;
        readIndex = written - (size_t) std::ceil (distance / step) - 2;
        for (size_t i = readIndex - 2; i < written; ++i)
            positions[i & mask] = distance - (double) (written - i) * step;

        modulation = previousModulation = 0.0;
        pinchPhase = capstanPhase = 0.0;
        random = 0x2545F491u;
        drift.reset();
        rough.reset();
        counter = 0;
        quietSamples = 0;
        asleep = false;
        shownDelay.store (1000.0 * distance / tapeSpeed);

        uint32_t seed = 1;
        for (auto& ch : channels)
        {
            std::fill (ch.history.begin(), ch.history.end(), 0.0);
            ch.historyPosition = 0;
            ch.fet.reset();
            ch.brightFet.reset();
            ch.record.net.reset();
            ch.play.net.reset();
            ch.os.reset();
            for (auto& f : ch.squeeze)
                f.reset();
            ch.gateIn = ch.gateLow = ch.gateTop = ch.lift = ch.inverse = ch.curveIn = ch.flux = 0.0;
            ch.noise = 0x9E3779B9u * seed++;
        }
        cook();
    }

    void setControls (const Controls& c) noexcept { target = c; }
    const Controls& controls() const noexcept { return target; }

    /** The delay now (ms), for the editor. */
    double currentDelayMs() const noexcept { return shownDelay.load(); }

    static bool syncInRange (double seconds) noexcept
    {
        return seconds >= syncShortestDelay * 0.999 && seconds <= syncLongestDelay * 1.001;
    }

    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        const int count = std::min (numChannels, (int) channels.size());
        if (count <= 0)
            return;
        applyTargets();

        bool silentIn = true;
        for (int c = 0; c < count && silentIn; ++c)
            for (int n = 0; n < numSamples; ++n)
                if (std::abs (data[c][n]) > 1e-7f) { silentIn = false; break; }
        if (asleep && silentIn && ! target.noise)
        {
            for (int c = 0; c < count; ++c)
                std::fill (data[c], data[c] + numSamples, 0.0f);
            shownDelay.store (1000.0 * targetDistance() / tapeSpeed);
            return;
        }
        if (asleep)
            reset();   // blank tape, and the head where the controls put it

        const double scale = fullScaleVolts(), outScale = outputScale() / scale;
        const double perAmp = curvePerAmp();
        const double headVolts = 3.0 / perAmp * referenceHeadVolts / referenceAmps;   // the curve's slope at rest is 1 / 3
        const double noiseLevel = target.noise ? 2.2e-6 * std::sqrt (0.5 * sampleRate / 20000.0) : 0.0;
        const double wantedDistance = targetDistance();
        const double gateFeedback = 1.0 - 2.0 * pi * gateLowHz / sampleRate;

        for (int n = 0; n < numSamples; ++n)
        {
            if (counter == 0)
                controlUpdate();
            counter = (counter + 1) % controlInterval;
            advance (wantedDistance);

            // Where the playback head reads. The record head is always ahead of it
            const double want = position;
            while (readIndex + 3 < written && positions[(readIndex + 1) & mask] <= want)
                ++readIndex;
            while (readIndex + mask > written + 4 && positions[readIndex & mask] > want)
                --readIndex;
            const double p0 = positions[readIndex & mask], p1 = positions[(readIndex + 1) & mask];
            const double frac = std::clamp ((want - p0) / std::max (p1 - p0, 1e-12), 0.0, 1.0);

            double quiet = 0.0;
            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[(size_t) c];

                // Playback: the flux's rate of change, the losses, the amp and its swing
                const double flux = read (ch.tape, readIndex, frac);
                ch.historyPosition = (ch.historyPosition == 0 ? taps : ch.historyPosition) - 1;
                ch.history[(size_t) ch.historyPosition] = ch.history[(size_t) (ch.historyPosition + taps)] = flux - ch.flux;
                ch.flux = flux;
                double head = 0.0;
                const double* h = ch.history.data() + ch.historyPosition;
                for (int j = 0; j < taps; ++j)
                    head += kernel[(size_t) j] * h[j];
                head *= headVolts;
                if (noiseLevel > 0.0)
                    head += noiseLevel * ModulationDsp::gaussian (ch.noise);
                const double played = ch.play.process (head);
                const double echo = played >= 0.0 ? softLimit (played, playbackUp, 0.8) : softLimit (played, playbackDown, 0.8);

                // The input stage
                const double jack = finiteOrZero (data[c][n]) * scale;
                ch.gateLow = gateFeedback * (ch.gateLow + jack - ch.gateIn);
                ch.gateIn = jack;
                ch.gateTop += gateHigh * (gateDivider * ch.gateLow - ch.gateTop);
                double id = 0.0;
                if (bright < 1.0) id += (1.0 - bright) * ch.fet.process (ch.gateTop, 0.0);
                if (bright > 0.0) id += bright * ch.brightFet.process (ch.gateTop, fetCap);

                // The drain, the record amp's summing and the output, in one circuit. The stage
                // inverts; the output is taken inverted, so the dry comes out as it went in
                auto& net = ch.record.net;
                net.setSource (ch.record.fet, id * Fet::drainOhms);
                net.setSource (ch.record.echo, echo);
                net.step();
                const double current = recordGain * RecordNetwork::headCurrent (net.voltage (RecordNetwork::base4), net.voltage (RecordNetwork::emitter4));

                // The record amp's limits and the tape, oversampled
                double fast[oversampling];
                ch.os.up (current, fast);
                for (auto& v : fast)
                    v = magnetize (ch, perAmp * (v >= 0.0 ? softLimit (v, recordSaturation, 0.85) : softLimit (v, recordCutOff, 0.85)));
                double recorded = ch.os.down (fast);

                // The head sliding along with the tape records more in less of it: what then goes
                // past the sample rate as it's played back can't be there
                if (squeezing > 0.0)
                {
                    double y = recorded;
                    for (auto& f : ch.squeeze)
                        y = f.process (y);
                    recorded += squeezing * (y - recorded);
                }
                ch.tape[written & mask] = recorded;

                const double out = net.voltage (RecordNetwork::output);
                data[c][n] = (float) (out * outScale);
                quiet = std::max ({ quiet, std::abs (out), std::abs (echo), std::abs (id) * Fet::drainOhms });
            }
            ++written;
            quietSamples = quiet < quietVolts ? quietSamples + 1 : 0;
        }

        shownDelay.store (1000.0 * distance / tapeSpeed);
        if (silentIn && ! target.noise && (double) quietSamples > std::max (1.0, distance / tapeSpeed + 0.25) * sampleRate)
            asleep = true;
    }

private:
    struct Channel
    {
        std::vector<double> tape, history;
        int historyPosition = 0;
        Fet fet, brightFet;
        RecordNetwork record;
        PlaybackNetwork play;
        Oversampler os;
        std::array<Biquad, 2> squeeze;
        double gateIn = 0.0, gateLow = 0.0, gateTop = 0.0, lift = 0.0, inverse = 0.0, curveIn = 0.0, flux = 0.0;
        uint32_t noise = 1;
    };

    std::array<Smoothed*, 4> smoothedControls() noexcept { return { &sustain, &volume, &recordLevel, &wear }; }

    void applyTargets() noexcept
    {
        sustain.target = std::clamp (target.sustain, 0.0, 1.0);
        volume.target = std::clamp (target.volume, 0.0, 1.0);
        recordLevel.target = std::clamp (target.recordLevel, 0.0, 1.0);
        wear.target = std::clamp (target.wear, 0.0, 1.0);
    }

    /** Where the record head is heading: its distance from the playback head (m). */
    double targetDistance() const noexcept
    {
        const double delay = target.syncSeconds > 0.0 ? std::clamp (target.syncSeconds, syncShortestDelay, syncLongestDelay) : delayFor (target.delay);
        return tapeSpeed * delay;
    }

    double noiseNorm (double hz) const
    {
        Biquad b;
        b.setLowPass (hz, 0.7071, controlRate);
        double energy = 0.0;
        for (int i = 0; i < (int) (10.0 * controlRate); ++i)
        {
            const double y = b.process (i == 0 ? 1.0 : 0.0);
            energy += y * y;
        }
        return 1.0 / std::sqrt (std::max (energy, 1e-30));
    }

    /** A one-pole low-pass (trapezoidal). */
    static double lowPass (double x, double& state, double g) noexcept
    {
        const double v = (x - state) * g, y = v + state;
        state = y + v;
        return y;
    }

    /** One oversampled sample: the lift, the curve (averaged between samples: its integral's slope,
        so less folds back) and the lift's inverse. The output is in the curve's own units. */
    double magnetize (Channel& ch, double x) const noexcept
    {
        const double h = x + (liftPoleHz / liftZeroHz - 1.0) * (x - lowPass (x, ch.lift, liftPole));
        const double from = ch.curveIn, step = h - from;
        ch.curveIn = h;
        const double m = std::abs (step) < 1e-4 ? TapeCurve::langevin (0.5 * (h + from))
                                                : (TapeCurve::integral (h) - TapeCurve::integral (from)) / step;
        return m + (liftZeroHz / liftPoleHz - 1.0) * (m - lowPass (m, ch.inverse, liftZero));
    }

    /** One sample of the transport: the tape, the slide, and where on the tape this is recorded. */
    void advance (double wanted) noexcept
    {
        const double u = (double) counter / controlInterval;
        const double m = previousModulation + u * (modulation - previousModulation);
        const double moved = tapeSpeed * (1.0 + m) / sampleRate;
        position += moved;

        slideStage += slideSmoothing * (wanted - slideStage);
        const double slid = slideSmoothing * (slideStage - distance);
        distance += slid;
        relative = (moved + slid) / moved;   // the head's speed along the tape, over the tape's

        // The oversampler's few samples are taken off the path, so the delay is what's shown. When
        // the head goes back along the tape, what it passes is recorded over: it has to come
        // forward over it again before any reaches the playback head
        const double at = position + distance - moved * SaturationDsp::latencySamples;
        while (written > mask + 8 && positions[(written - 1) & mask] >= at)
            --written;
        blank = std::min (blank, written);
        positions[written & mask] = at;
        if (readIndex + 3 > written)
            readIndex = written - 3;
    }

    /** Four-point Hermite between samples i and i + 1; what's before blank is blank tape. */
    double read (const std::vector<double>& tape, size_t i, double t) const noexcept
    {
        const auto at = [&] (size_t j) { return j >= blank && j < written ? tape[j & mask] : 0.0; };
        const double y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const double c1 = 0.5 * (y2 - y0);
        const double c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
        const double c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    void cook() noexcept
    {
        for (auto& ch : channels)
            ch.record.setControls (ModulationDsp::audioTaper (recordLevel.current), sustain.current, ModulationDsp::audioTaper (volume.current));

        const double w = wear.current * (SlideLosses::wears - 1);
        const int i = std::min (SlideLosses::wears - 2, (int) w);
        const double f = w - i;
        const double* a = losses->kernels.data() + (size_t) (i * taps);
        for (int j = 0; j < taps; ++j)
            kernel[(size_t) j] = a[j] + f * (a[j + taps] - a[j]);
    }

    /** Every controlInterval samples. */
    void controlUpdate() noexcept
    {
        bool moving = false;
        for (auto* s : smoothedControls())
            if (s->moving())
            {
                s->step (smoothing);
                moving = true;
            }
        if (moving)
            cook();

        // Bright fades between two copies of the stage; the one not heard starts afresh
        const double wanted = target.bright ? 1.0 : 0.0;
        if (std::abs (wanted - bright) > 0.0)
        {
            if (bright <= 0.0 || bright >= 1.0)
                for (auto& ch : channels)
                    (wanted > 0.5 ? ch.brightFet : ch.fet).reset();
            bright = std::clamp (bright + (wanted > bright ? 1.0 : -1.0) / (0.02 * controlRate), 0.0, 1.0);
        }

        // The slide's squeeze: a low-pass at the share of the band that's still there
        const double share = std::clamp (relative, 0.02, 1.0);
        squeezing = std::clamp ((0.98 - share) / 0.08, 0.0, 1.0);
        if (squeezing > 0.0)
            for (auto& ch : channels)
            {
                ch.squeeze[0].setLowPass (0.42 * sampleRate * share, 0.541, sampleRate);
                ch.squeeze[1].setLowPass (0.42 * sampleRate * share, 1.307, sampleRate);
            }

        // Wow and flutter
        const double t = 1.0 / controlRate;
        pinchPhase += pinchHz * t;
        capstanPhase += capstanHz * t;
        pinchPhase -= std::floor (pinchPhase);
        capstanPhase -= std::floor (capstanPhase);
        const double slow = driftNorm * drift.process (ModulationDsp::gaussian (random));
        const double band = roughNorm * rough.process (ModulationDsp::gaussian (random));
        constexpr double root2 = 1.41421356237;
        // Shares (rms) whose squares add up to 1
        previousModulation = modulation;
        modulation = flutterFor (wear.current)
                   * (0.55 * slow + 0.45 * band + root2 * (0.40 * std::sin (2.0 * pi * pinchPhase) + 0.20 * std::sin (4.0 * pi * pinchPhase)
                                                           + 0.545 * std::sin (2.0 * pi * capstanPhase)));
    }

    Controls target;
    Smoothed sustain, volume, recordLevel, wear;
    std::vector<Channel> channels;
    std::vector<double> positions, kernel;
    const SlideLosses* losses = nullptr;
    size_t mask = 0, written = 0, readIndex = 0, blank = 0;
    double position = 0.0, distance = 0.1, slideStage = 0.1, relative = 1.0, squeezing = 0.0;
    double modulation = 0.0, previousModulation = 0.0, pinchPhase = 0.0, capstanPhase = 0.0;
    double driftNorm = 1.0, roughNorm = 1.0, bright = 0.0, fetCap = 0.0, gateHigh = 1.0;
    double liftZero = 0.0, liftPole = 0.0;
    double sampleRate = 48000.0, controlRate = 3000.0, smoothing = 0.0, slideSmoothing = 0.0;
    Biquad drift, rough;
    int taps = 64, counter = 0;
    int64_t quietSamples = 0;
    bool asleep = false;
    uint32_t random = 1;
    RelaxedValue shownDelay;
};
} // namespace Slide
} // namespace TapeEchoDsp
