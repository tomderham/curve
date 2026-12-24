/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham
   Portions Copyright (c) 2022-2023 Steven Atkinson (NeuralAmpModelerPlugin's
   ResamplingNAM, which this follows)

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

// Built with the NAM core (third_party/NeuralAmpModelerCore), Eigen and AudioDSPTools'
// resampler, in the NAM library CMake makes, so none of them reach the rest of Curve.

#include "NamModel.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <functional>
#include <mutex>
#include <variant>
#include <vector>

#include "NAM/activations.h"
#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#include "NAM/slimmable.h"

// AudioDSPTools' resampler uses two of iPlug2's constants without declaring them
namespace iplug { constexpr double PI = 3.14159265358979323846; }
namespace dsp { constexpr int DEFAULT_BLOCK_SIZE = 512; }
#include "dsp/ResamplingContainer/ResamplingContainer.h"

// The resampler's filter tables, 3 MB for each kind of resampler, are filled the first time one is
// made. As a template's members they'd be weak symbols, which the linker stores in the binary,
// zeros and all; defined here, they're ordinary ones, which take no space in it. The sizes are the
// header's: kTablePoints + 1 by kFilterWidth (2 A)
#define CURVE_NAM_RESAMPLER_TABLES(channels)                                                             \
    template <> double dsp::LanczosResampler<double, channels, 12>::sTable alignas (16)[8192 + 1][24] {};    \
    template <> double dsp::LanczosResampler<double, channels, 12>::sDeltaTable alignas (16)[8192 + 1][24] {};
CURVE_NAM_RESAMPLER_TABLES (1)
CURVE_NAM_RESAMPLER_TABLES (2)
#undef CURVE_NAM_RESAMPLER_TABLES

namespace NamDsp
{
    namespace
    {
        // A Lanczos filter of 12, as Gateway's
        template <int Outputs>
        using Resampler = dsp::ResamplingContainer<double, 1, 12, Outputs>;

        // The first resampler of each kind fills its tables, without a lock: done here once, before
        // any other's made, as they are on several threads (each node's loader, and the message thread)
        void fillResamplerTables()
        {
            static std::once_flag filled;
            std::call_once (filled, []
            {
                Resampler<1> one (48000.0);
                one.Reset (44100.0, 64);
                Resampler<2> two (48000.0);
                two.Reset (44100.0, 64);
            });
        }
    }

    struct Model::Impl
    {
        std::unique_ptr<nam::DSP> dsp;
        Info info;
        double host = 48000.0, modelRate = 48000.0, slimValue = 0.0;
        int maxFrames = 512;
        bool resampling = false;
        std::variant<std::monostate, std::unique_ptr<Resampler<1>>, std::unique_ptr<Resampler<2>>> resampler;
        std::function<void (double**, double**, int)> runModel;   // made once: copying it doesn't allocate
    };

    Model::Model (std::unique_ptr<Impl> i) : impl (std::move (i)) {}
    Model::~Model() = default;

    const Info& Model::info() const noexcept   { return impl->info; }
    double Model::hostRate() const noexcept    { return impl->host; }
    int Model::maxBlock() const noexcept       { return impl->maxFrames; }
    double Model::slim() const noexcept        { return impl->slimValue; }

    int Model::latency() const noexcept
    {
        if (auto* r = std::get_if<std::unique_ptr<Resampler<1>>> (&impl->resampler))
            return (*r)->GetLatency();
        if (auto* r = std::get_if<std::unique_ptr<Resampler<2>>> (&impl->resampler))
            return (*r)->GetLatency();
        return 0;
    }

    std::unique_ptr<Model> Model::load (const std::string& utf8Path, double hostRate, int maxBlock, double slim, std::string& error)
    {
        auto impl = std::make_unique<Impl>();
        impl->host = hostRate > 0.0 ? hostRate : 48000.0;
        impl->maxFrames = std::max (1, maxBlock);
        impl->slimValue = std::clamp (slim, 0.0, 1.0);

        try
        {
            // Not warmed up yet: that's done once it's sized for this session, below
            nam::dspData config;
            nam::DspLoadOptions options;
            options.prewarm = false;
            impl->dsp = nam::get_dsp (std::filesystem::path (utf8Path), config, options);

            if (impl->dsp == nullptr)
            {
                error = "Not a model";
                return {};
            }

            auto& model = *impl->dsp;
            if (model.NumInputChannels() != 1)
            {
                error = "The model has " + std::to_string (model.NumInputChannels()) + " inputs; only models with one are played";
                return {};
            }
            if (model.NumOutputChannels() < 1 || model.NumOutputChannels() > 2)
            {
                error = "The model has " + std::to_string (model.NumOutputChannels()) + " outputs; only models with one or two are played";
                return {};
            }

            // A damaged file's could ask for more memory than there is
            if (const auto rate = model.GetExpectedSampleRate(); rate > 0.0 && ! (rate >= 8000.0 && rate <= 768000.0))
            {
                error = "The model's sample rate can't be right";
                return {};
            }

            auto& info = impl->info;
            info.architecture = config.architecture;
            info.sampleRateKnown = model.GetExpectedSampleRate() > 0.0;
            // Older models don't say: nearly all were made at 48 kHz, as Gateway assumes
            info.sampleRate = info.sampleRateKnown ? model.GetExpectedSampleRate() : 48000.0;
            info.anyRate = model.SupportsArbitrarySampleRate();
            info.outputs = model.NumOutputChannels();
            // Levels no model has are left out, as if the file didn't say
            const auto sane = [] (double db) { return std::abs (db) <= 100.0 ? std::optional<double> (db) : std::nullopt; };
            if (model.HasLoudness())
                info.loudness = sane (model.GetLoudness());
            if (model.HasInputLevel())
                info.inputLevel = sane (model.GetInputLevel());
            if (model.HasOutputLevel())
                info.outputLevel = sane (model.GetOutputLevel());

            auto* slimmable = dynamic_cast<nam::SlimmableModel*> (impl->dsp.get());
            info.slimmable = slimmable != nullptr;

            impl->resampling = ! info.anyRate && std::abs (info.sampleRate - impl->host) > 0.5;
            impl->modelRate = info.anyRate ? impl->host : info.sampleRate;

            // The most the resampler hands the model at once
            const int modelFrames = impl->resampling
                                        ? (int) std::ceil ((double) impl->maxFrames * impl->modelRate / impl->host) + 1
                                        : impl->maxFrames;

            if (slimmable != nullptr)
                slimmable->SetSlimmableSize (impl->slimValue);

            model.Reset (impl->modelRate, modelFrames);   // and warms it up

            // A slimmable model may switch to its new size on its next block, which would delete
            // the old size on the audio thread: switched here instead, then warmed up again
            if (slimmable != nullptr)
            {
                double silence = 0.0, out[2] = { 0.0, 0.0 };
                double* in[1] = { &silence };
                double* outs[2] = { &out[0], &out[1] };
                model.process (in, outs, 1);
                model.Reset (impl->modelRate, modelFrames);
            }

            if (impl->resampling)
            {
                fillResamplerTables();

                if (info.outputs == 1)
                {
                    auto r = std::make_unique<Resampler<1>> (impl->modelRate);
                    r->Reset (impl->host, impl->maxFrames);
                    impl->resampler = std::move (r);
                }
                else
                {
                    auto r = std::make_unique<Resampler<2>> (impl->modelRate);
                    r->Reset (impl->host, impl->maxFrames);
                    impl->resampler = std::move (r);
                }

                auto* dspPtr = impl->dsp.get();
                impl->runModel = [dspPtr] (double** in, double** out, int frames) { dspPtr->process (in, out, frames); };
            }
        }
        catch (const std::exception& e)
        {
            error = e.what();
            return {};
        }
        catch (...)
        {
            error = "Can't read this file as a model";
            return {};
        }

        return std::unique_ptr<Model> (new Model (std::move (impl)));
    }

    void Model::process (const double* input, double* const* output, int frames) noexcept
    {
        auto& m = *impl;
        double* outs[2] = { output[0], m.info.outputs > 1 ? output[1] : output[0] };

        // In pieces no longer than it was made ready for
        for (int start = 0; start < frames; start += m.maxFrames)
        {
            const int n = std::min (m.maxFrames, frames - start);
            double* in[1] = { const_cast<double*> (input + start) };
            double* out[2] = { outs[0] + start, outs[1] + start };

            if (auto* r1 = std::get_if<std::unique_ptr<Resampler<1>>> (&m.resampler))
                (*r1)->ProcessBlock (in, out, n, m.runModel);
            else if (auto* r2 = std::get_if<std::unique_ptr<Resampler<2>>> (&m.resampler))
                (*r2)->ProcessBlock (in, out, n, m.runModel);
            else
                m.dsp->process (in, out, n);
        }
    }

    int resamplingLatency (double hostRate, double modelRate)
    {
        if (! (hostRate > 0.0) || ! (modelRate > 0.0) || std::abs (hostRate - modelRate) <= 0.5)
            return 0;

        fillResamplerTables();
        Resampler<1> r (modelRate);
        r.Reset (hostRate, 512);
        return r.GetLatency();
    }

    void useFastTanh()
    {
        nam::activations::Activation::enable_fast_tanh();
    }
}
