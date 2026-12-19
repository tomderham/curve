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

// A Neural Amp Modeler model, loaded from a .nam file and run at the session's sample rate: the
// NAM Loader's processing, with no JUCE, so the tests build it on its own. It keeps the NAM core
// and Eigen out of everything that includes it (see NamModel.cpp).

#include <memory>
#include <optional>
#include <string>

namespace NamDsp
{
    /** What a model says about itself. */
    struct Info
    {
        std::string architecture;           // e.g. "WaveNet", "SlimmableContainer"
        double sampleRate = 48000.0;        // what it was trained at (48 kHz if the file doesn't say)
        bool sampleRateKnown = false;
        bool anyRate = false;               // runs at any rate, so it isn't resampled
        int outputs = 1;                    // 1 or 2; its input is always mono
        bool slimmable = false;             // has a Slim control
        std::optional<double> loudness;     // dB, for Normalized
        std::optional<double> inputLevel;   // dBu at 0 dBFS, for calibration
        std::optional<double> outputLevel;  // dBu at 0 dBFS, for Calibrated
    };

    /** The level Normalized brings a model to, in dB, as Gateway does. */
    constexpr double normalizedLoudness = -18.0;

    class Model
    {
    public:
        ~Model();

        /** Reads a .nam file and gets it ready to run at hostRate, in blocks of up to maxBlock:
            resampled when it was trained at another rate, sized as slim says (0 to 1) if it's
            slimmable, and warmed up so its first output is settled. Not real-time: allocates, and
            may take a moment for a large model. Null, with error set, if it can't be read or isn't
            a model with one input and one or two outputs. */
        static std::unique_ptr<Model> load (const std::string& utf8Path, double hostRate, int maxBlock,
                                            double slim, std::string& error);

        /** Real-time. input: one channel; output: info().outputs channels; frames up to maxBlock. */
        void process (const double* input, double* const* output, int frames) noexcept;

        const Info& info() const noexcept;
        double hostRate() const noexcept;
        int maxBlock() const noexcept;
        double slim() const noexcept;

        /** Samples of delay the resampling adds; 0 at the model's own rate. */
        int latency() const noexcept;

    private:
        struct Impl;
        explicit Model (std::unique_ptr<Impl>);
        std::unique_ptr<Impl> impl;
    };

    /** The delay resampling adds between a session at hostRate and a model trained at modelRate:
        0 when they're the same. Allocates (not real-time). */
    int resamplingLatency (double hostRate, double modelRate);

    /** The core's faster tanh, as Gateway uses. Once, before any model runs: it's process-wide. */
    void useFastTanh();
}
