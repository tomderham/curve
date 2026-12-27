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

// What NamModel.cpp adds to the NAM core, for the audio thread. Included only there, and by its
// tests: it brings Eigen and the core with it.

#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "NAM/convnet.h"
#include "NAM/model_config.h"

// AudioDSPTools' resampler uses this constant of iPlug2's without declaring it
namespace iplug { constexpr double PI = 3.14159265358979323846; }
#include "dsp/ResamplingContainer/Dependencies/LanczosResampler.h"

namespace NamDsp
{
    /**
        The core's ConvNet, without the matrices it allocates in every block: they're made once, in
        SetMaxBufferSize(). The layers are the core's own.
    */
    class ConvNet final : public nam::convnet::ConvNet
    {
    public:
        ConvNet (const nam::convnet::ConvNetConfig& c, std::vector<float>& weights, double rate)
            : nam::convnet::ConvNet (c.in_channels, c.out_channels, c.channels, c.dilations, c.batchnorm, c.activation, weights, rate, c.groups),
              channels (c.channels),
              headWeights (c.out_channels, c.channels),
              headBias (c.out_channels)
        {
            // The head's come last, a row for each output, then the biases. The core's constructor
            // has checked that there are as many weights as there should be
            const float* w = weights.data() + weights.size() - (size_t) (c.out_channels * (c.channels + 1));

            for (int out = 0; out < c.out_channels; ++out)
                for (int ch = 0; ch < c.channels; ++ch)
                    headWeights (out, ch) = *w++;

            for (int out = 0; out < c.out_channels; ++out)
                headBias (out) = *w++;
        }

        void SetMaxBufferSize (const int maxFrames) override
        {
            nam::convnet::ConvNet::SetMaxBufferSize (maxFrames);
            input.setZero (NumInputChannels(), maxFrames);
            signal.setZero (channels, maxFrames);
        }

        void process (NAM_SAMPLE** in, NAM_SAMPLE** out, const int numFrames) override
        {
            for (int start = 0; start < numFrames;)
            {
                const int n = std::min (numFrames - start, (int) input.cols());

                if (n <= 0)
                    return;   // not prepared

                for (int i = 0; i < n; ++i)
                    for (int ch = 0; ch < (int) input.rows(); ++ch)
                        input (ch, i) = (float) in[ch][start + i];

                for (size_t b = 0; b < _blocks.size(); ++b)
                {
                    _blocks[b].Process (b == 0 ? input : signal, n);
                    signal.leftCols (n) = _blocks[b].GetOutput (n);
                }

                for (int ch = 0; ch < (int) headWeights.rows(); ++ch)
                    for (int i = 0; i < n; ++i)
                        out[ch][start + i] = headWeights.row (ch).dot (signal.col (i)) + headBias (ch);

                start += n;
            }
        }

    private:
        const int channels;
        Eigen::MatrixXf headWeights;
        Eigen::VectorXf headBias;
        Eigen::MatrixXf input, signal;   // a row for each channel, a column for each frame
    };

    /** The name ConvNet is registered with. The core's registry has its own as "ConvNet", which
        can't be replaced, so a file's is renamed as it's read. */
    constexpr const char* convNetName = "CurveConvNet";

    struct ConvNetConfig final : public nam::ModelConfig
    {
        explicit ConvNetConfig (const nlohmann::json& json) : config (nam::convnet::parse_config_json (json)) {}

        std::unique_ptr<nam::DSP> create (std::vector<float> weights, double rate) override
        {
            return std::make_unique<ConvNet> (config, weights, rate);
        }

        nam::convnet::ConvNetConfig config;
    };

    /** Has a model file's ConvNets, itself or any inside it (e.g. a container's), made by Curve's. */
    inline void useOwnConvNet (nlohmann::json& json)
    {
        if (json.is_object())
        {
            if (const auto name = json.find ("architecture"); name != json.end() && *name == "ConvNet")
                *name = convNetName;

            for (auto& item : json)
                useOwnConvNet (item);
        }
        else if (json.is_array() && ! json.empty() && json.front().is_structured())   // not the weights
        {
            for (auto& item : json)
                useOwnConvNet (item);
        }
    }

    /**
        Runs a model at its own rate in a session at another, as AudioDSPTools' ResamplingContainer
        does, whose resamplers it uses and whose output it matches to the bit. That one writes to
        the console, or throws, if it ever comes up short, on the audio thread; this one plays the
        last sample on.
    */
    template <int Outputs>
    class Resampler
    {
        static constexpr size_t filterSize = 12;   // as Gateway's
        using In = dsp::LanczosResampler<double, 1, filterSize>;
        using Out = dsp::LanczosResampler<double, Outputs, filterSize>;

    public:
        /** Allocates. */
        Resampler (double hostRate, double modelRate, int maxFrames)
            : hostPerModel (hostRate / modelRate),
              toModel (std::make_unique<In> ((float) hostRate, (float) modelRate)),
              toHost (std::make_unique<Out> ((float) modelRate, (float) hostRate))
        {
            // Primed with silence, so the first block has all it needs
            const auto primed = toHost->GetNumSamplesRequiredFor (1);
            latency = (int) toModel->GetNumSamplesRequiredFor (primed);
            const auto size = (size_t) std::max (modelFrames (maxFrames), (int) primed);
            modelIn.assign (size, 0.0);

            for (auto& channel : modelOut)
                channel.assign (size, 0.0);

            std::vector<double> silence ((size_t) latency);
            double* in[1] = { silence.data() };
            toModel->PushBlock (in, (size_t) latency);

            double* model[1] = { modelIn.data() };
            const auto got = toModel->PopBlock (model, primed);

            if (got < primed)
                throw std::runtime_error ("The model can't be resampled to this rate");

            double* outs[Outputs];
            pointers (outs);
            toHost->PushBlock (outs, got);
        }

        int getLatency() const noexcept   { return latency; }

        /** Real-time. Up to as many frames as it was made for. */
        void process (double** in, double** out, int numFrames, nam::DSP& model)
        {
            toModel->PushBlock (in, (size_t) numFrames);
            const auto most = std::min ((size_t) modelFrames (numFrames), modelIn.size());
            double* modelInput[1] = { modelIn.data() };
            double* modelOutput[Outputs];
            pointers (modelOutput);

            while (toModel->GetNumSamplesRequiredFor (1) == 0)
            {
                const auto got = toModel->PopBlock (modelInput, most);

                if (got == 0)
                    break;

                model.process (modelInput, modelOutput, (int) got);
                toHost->PushBlock (modelOutput, got);
            }

            const auto got = (int) toHost->PopBlock (out, (size_t) numFrames);

            for (int ch = 0; ch < Outputs; ++ch)
                std::fill (out[ch] + got, out[ch] + numFrames, got > 0 ? out[ch][got - 1] : 0.0);

            toModel->RenormalizePhases();
            toHost->RenormalizePhases();
        }

    private:
        int modelFrames (int hostFrames) const noexcept   { return (int) std::ceil ((double) hostFrames / hostPerModel); }

        void pointers (double** p) noexcept
        {
            for (int ch = 0; ch < Outputs; ++ch)
                p[ch] = modelOut[ch].data();
        }

        const double hostPerModel;
        std::unique_ptr<In> toModel;
        std::unique_ptr<Out> toHost;
        std::vector<double> modelIn, modelOut[Outputs];
        int latency = 0;
    };
}
