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

// Trains a Neural Amp Modeler (A2) model on this Mac's GPU, for the NAM Capture: a program of its own in the
// app's Helpers folder, so nobody else loads it, and training can't take Curve down with it.
//
//   CurveNamTrainer <input.wav> <target.wav> <out.nam> [--epochs 100] [--seed 0] [--delay 0] [--name text]
//                   [--loudness loudness.wav] [--stop-with-stdin] [--check model.nam]
//
// input.wav: the sound NamCaptureSignal makes. target.wav: the same through what's captured, as long.
// --delay: how late the target is, in samples; negative makes the model answer a little later than the target.
// --stop-with-stdin: gives up when its standard input closes, so it doesn't outlive a Curve that's gone.
// --check: no training; prints the error of a .nam of the same design on the part to check with.
//
// Prints a line per epoch: epoch, seconds, error (ESR) of the small and of the full model. What goes wrong is said
// on standard error after "error: ", with an exit code of 1, and out.nam is only ever written whole.
//
// The network, loss and schedule follow neural-amp-modeler 0.13's defaults: two sizes (3 and 8 channels) trained
// side by side; mean square error plus 0.0005 of auraloss's multi-resolution spectral loss; Adam from 0.004, times
// 0.994 an epoch (see third_party/nam-capture for their licenses).

#import <Foundation/Foundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <MetalPerformanceShadersGraph/MetalPerformanceShadersGraph.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <numeric>
#include <random>
#include <string>
#include <vector>
#include <thread>
#include <unistd.h>
#include "../Plugins/NamCaptureSignal.h"

using Tensor = MPSGraphTensor*;
using Shape = NSArray<NSNumber*>*;

static const int kernels[]   = { 6,6,6,6,6,6,6, 6,6,6,6,6,6,6, 15,15, 6,6,6,6,6,6,6 };
static const int dilations[] = { 1,3,7,17,41,101,239, 1,3,7,17,41,101,239, 1,13, 1,3,7,17,41,101,239 };
static constexpr int numLayers = 23, headKernel = 16, batch = 16, window = 8192, rate = NamCaptureSignal::sampleRate;
static constexpr int trainStart = NamCaptureSignal::trainStart, validationLength = NamCaptureSignal::checkLength;
static constexpr float headScale = 0.01f, slope = 0.01f, spectralWeight = 0.0005f;

[[noreturn]] static void fail (const std::string& why) { std::fprintf (stderr, "error: %s\n", why.c_str()); std::fflush (stderr); std::_Exit (1); }

static int receptiveField()
{
    int r = headKernel;
    for (int i = 0; i < numLayers; ++i) r += (kernels[i] - 1) * dilations[i];
    return r;
}

static std::vector<float> readWav (const char* path)
{
    ExtAudioFileRef file = nullptr;
    NSURL* url = [NSURL fileURLWithPath: @(path)];
    if (ExtAudioFileOpenURL ((__bridge CFURLRef) url, &file) != noErr) fail (std::string ("can't open ") + path);
    AudioStreamBasicDescription d {}; UInt32 size = sizeof (d);
    ExtAudioFileGetProperty (file, kExtAudioFileProperty_FileDataFormat, &size, &d);
    if (d.mSampleRate != rate || d.mChannelsPerFrame != 1) fail (std::string (path) + " isn't 48 kHz mono");
    AudioStreamBasicDescription c {}; c.mSampleRate = rate; c.mFormatID = kAudioFormatLinearPCM; c.mChannelsPerFrame = 1;
    c.mFormatFlags = kAudioFormatFlagsNativeFloatPacked; c.mBitsPerChannel = 32; c.mFramesPerPacket = 1; c.mBytesPerFrame = c.mBytesPerPacket = 4;
    ExtAudioFileSetProperty (file, kExtAudioFileProperty_ClientDataFormat, sizeof (c), &c);
    std::vector<float> all, part (1 << 16);
    for (;;)
    {
        AudioBufferList b; b.mNumberBuffers = 1; b.mBuffers[0] = { 1, (UInt32) (part.size() * 4), part.data() };
        UInt32 n = (UInt32) part.size();
        if (ExtAudioFileRead (file, &n, &b) != noErr) fail (std::string ("can't read ") + path);
        if (n == 0) break;
        all.insert (all.end(), part.begin(), part.begin() + n);
    }
    ExtAudioFileDispose (file);
    return all;
}

// One size of the network. Its weights are one list, in the order a .nam file has them (without the head scale at the end)
struct Net
{
    int channels = 0;
    struct Piece { int offset, out, in, kernel; bool bias; };       // a convolution's weights, or a bias (kernel 0)
    std::vector<Piece> pieces;
    int count = 0;
    Tensor variable = nil, momentum = nil, velocity = nil;
    std::vector<Tensor> tensors;                                    // the pieces, shaped for the convolutions
    std::vector<float> best;
    double bestError = 1e9;

    void add (int out, int in, int kernel, bool bias)
    {
        pieces.push_back ({ count, out, in, kernel, false }); count += out * in * kernel;
        if (bias) { pieces.push_back ({ count, out, in, kernel, true }); count += out; }
    }

    explicit Net (int c) : channels (c)
    {
        add (c, 1, 1, false);
        for (int k : kernels) { add (c, c, k, true); add (c, 1, 1, false); add (c, c, 1, true); }
        add (1, c, headKernel, true);
    }

    std::vector<float> randomWeights (std::mt19937& random) const    // uniform to 1 over the root of the inputs, as PyTorch starts
    {
        std::vector<float> w ((size_t) count);
        for (auto& p : pieces)
        {
            const float to = 1.0f / std::sqrt ((float) (p.in * p.kernel));
            std::uniform_real_distribution<float> u (-to, to);
            for (int i = 0, n = p.bias ? p.out : p.out * p.in * p.kernel; i < n; ++i) w[(size_t) (p.offset + i)] = u (random);
        }
        return w;
    }

    void makeVariables (MPSGraph* g, const std::vector<float>& w)
    {
        Shape all = @[ @(count) ];
        std::vector<float> zeros ((size_t) count);
        const auto make = [&] (const std::vector<float>& v)
        { return [g variableWithData: [NSData dataWithBytes: v.data() length: v.size() * 4] shape: all dataType: MPSDataTypeFloat32 name: nil]; };
        variable = make (w); momentum = make (zeros); velocity = make (zeros);
        for (auto& p : pieces)
        {
            const int n = p.bias ? p.out : p.out * p.in * p.kernel;
            Tensor t = [g sliceTensor: variable dimension: 0 start: p.offset length: n name: nil];
            tensors.push_back ([g reshapeTensor: t withShape: p.bias ? @[ @1, @(p.out), @1, @1 ] : @[ @(p.out), @(p.in), @1, @(p.kernel) ] name: nil]);
        }
    }

    // x: [b, 1, 1, n]. Returns [b, 1, 1, n - receptive field + 1]
    Tensor run (MPSGraph* g, Tensor x, int length) const
    {
        size_t next = 0;
        const auto conv = [&] (Tensor in, int dilation, bool bias)
        {
            auto* d = [MPSGraphConvolution2DOpDescriptor descriptorWithStrideInX: 1 strideInY: 1 dilationRateInX: (NSUInteger) dilation dilationRateInY: 1 groups: 1
                                                                    paddingStyle: MPSGraphPaddingStyleExplicit dataLayout: MPSGraphTensorNamedDataLayoutNCHW
                                                                   weightsLayout: MPSGraphTensorNamedDataLayoutOIHW];
            Tensor y = [g convolution2DWithSourceTensor: in weightsTensor: tensors[next++] descriptor: d name: nil];
            return bias ? [g additionWithPrimaryTensor: y secondaryTensor: tensors[next++] name: nil] : y;
        };
        const auto last = [&] (Tensor t, int have, int want) { return have == want ? t : [g sliceTensor: t dimension: 3 start: have - want length: want name: nil]; };
        const int headLength = length - receptiveField() + headKernel;
        Tensor state = conv (x, 1, false), head = nil;
        int now = length;
        for (int i = 0; i < numLayers; ++i)
        {
            const int then = now - (kernels[i] - 1) * dilations[i];
            Tensor z = conv (state, dilations[i], true);
            z = [g additionWithPrimaryTensor: z secondaryTensor: conv (last (x, length, then), 1, false) name: nil];
            z = [g leakyReLUWithTensor: z alpha: slope name: nil];
            Tensor h = last (z, then, headLength);
            head = head == nil ? h : [g additionWithPrimaryTensor: head secondaryTensor: h name: nil];
            Tensor mixed = conv (z, 1, true);
            state = [g additionWithPrimaryTensor: last (state, now, then) secondaryTensor: mixed name: nil];
            now = then;
        }
        return [g multiplicationWithPrimaryTensor: conv (head, 1, true) secondaryTensor: [g constantWithScalar: headScale dataType: MPSDataTypeFloat32] name: nil];
    }
};

static Tensor scalar (MPSGraph* g, double v) { return [g constantWithScalar: v dataType: MPSDataTypeFloat32]; }

// The spectra's sizes, [rows, bins], of a [rows, 1, 1, window] signal: a transform of size points every hop, of a Hann window
struct Spectrum
{
    int size, hop, length;
    Tensor basis = nil, indices = nil;
    int frames = 0;

    Spectrum (MPSGraph* g, int s, int h, int l) : size (s), hop (h), length (l)
    {
        const int bins = size / 2 + 1;
        frames = 1 + window / hop;
        std::vector<float> b ((size_t) (length * bins * 2));
        for (int n = 0; n < length; ++n)
            for (int k = 0; k < bins; ++k)
            {
                const double w = 0.5 - 0.5 * std::cos (2 * M_PI * n / length), a = 2 * M_PI * ((long) k * n % size) / size;
                b[(size_t) (n * bins * 2 + k)] = (float) (w * std::cos (a)); b[(size_t) (n * bins * 2 + bins + k)] = (float) (w * std::sin (a));
            }
        basis = [g constantWithData: [NSData dataWithBytes: b.data() length: b.size() * 4] shape: @[ @(length), @(bins * 2) ] dataType: MPSDataTypeFloat32];
        // Each frame is centered on its hop, the signal mirrored at its ends
        std::vector<int32_t> at;
        for (int f = 0; f < frames; ++f)
            for (int n = 0; n < length; ++n)
            {
                int i = f * hop - length / 2 + n;
                if (i < 0) i = -i;
                if (i >= window) i = 2 * (window - 1) - i;
                at.push_back (i);
            }
        indices = [g constantWithData: [NSData dataWithBytes: at.data() length: at.size() * 4] shape: @[ @((int) at.size()) ] dataType: MPSDataTypeInt32];
    }

    Tensor magnitudes (MPSGraph* g, Tensor signal) const
    {
        const int bins = size / 2 + 1;
        Tensor t = [g reshapeTensor: signal withShape: @[ @(batch), @(window) ] name: nil];
        t = [g gatherWithUpdatesTensor: t indicesTensor: indices axis: 1 batchDimensions: 0 name: nil];
        t = [g reshapeTensor: t withShape: @[ @(batch * frames), @(length) ] name: nil];
        t = [g squareWithTensor: [g matrixMultiplicationWithPrimaryTensor: t secondaryTensor: basis name: nil] name: nil];
        t = [g additionWithPrimaryTensor: [g sliceTensor: t dimension: 1 start: 0 length: bins name: nil]
                         secondaryTensor: [g sliceTensor: t dimension: 1 start: bins length: bins name: nil] name: nil];
        return [g squareRootWithTensor: [g maximumWithPrimaryTensor: t secondaryTensor: scalar (g, 1.0e-8) name: nil] name: nil];
    }

    Tensor loss (MPSGraph* g, Tensor magnitude, Tensor target) const
    {
        Tensor d = [g subtractionWithPrimaryTensor: target secondaryTensor: magnitude name: nil];
        const auto norm = [&] (Tensor t) { return [g squareRootWithTensor: [g reductionSumWithTensor: [g squareWithTensor: t name: nil] axes: @[ @0, @1 ] name: nil] name: nil]; };
        Tensor convergence = [g divisionWithPrimaryTensor: norm (d) secondaryTensor: norm (target) name: nil];
        Tensor logs = [g subtractionWithPrimaryTensor: [g logarithmWithTensor: magnitude name: nil] secondaryTensor: [g logarithmWithTensor: target name: nil] name: nil];
        logs = [g meanOfTensor: [g absoluteWithTensor: logs name: nil] axes: @[ @0, @1 ] name: nil];
        return [g additionWithPrimaryTensor: [g reshapeTensor: convergence withShape: @[ @1 ] name: nil] secondaryTensor: [g reshapeTensor: logs withShape: @[ @1 ] name: nil] name: nil];
    }
};

static NSDictionary* modelJson (const Net& net, float outputGain, double loudness, NSDictionary* date)
{
    NSMutableArray *k = [NSMutableArray array], *d = [NSMutableArray array], *a = [NSMutableArray array], *gating = [NSMutableArray array], *second = [NSMutableArray array];
    for (int i = 0; i < numLayers; ++i)
    {
        [k addObject: @(kernels[i])]; [d addObject: @(dilations[i])]; [gating addObject: @"none"]; [second addObject: [NSNull null]];
        [a addObject: @{ @"type": @"LeakyReLU", @"negative_slope": @(0.01) }];
    }
    NSMutableDictionary* layer = [@{ @"input_size": @1, @"condition_size": @1, @"channels": @(net.channels), @"bottleneck": @(net.channels),
        @"head": @{ @"out_channels": @1, @"kernel_size": @(headKernel), @"bias": @YES }, @"kernel_sizes": k, @"dilations": d, @"activation": a,
        @"head1x1": @{ @"active": @NO, @"out_channels": @1, @"groups": @1 }, @"layer1x1": @{ @"active": @YES, @"groups": @1 },
        @"groups_input": @1, @"groups_input_mixin": @1, @"gating_mode": gating, @"secondary_activation": second, @"slimmable": [NSNull null] } mutableCopy];
    for (NSString* film in @[ @"conv_pre_film", @"conv_post_film", @"input_mixin_pre_film", @"input_mixin_post_film", @"activation_pre_film",
                              @"activation_post_film", @"layer1x1_post_film", @"head1x1_post_film" ])
        layer[film] = @{ @"active": @NO, @"shift": @YES, @"groups": @1 };
    NSMutableArray* w = [NSMutableArray array];
    for (float v : net.best) [w addObject: @(v)];
    const double scale = (double) headScale * outputGain;
    [w addObject: @(scale)];
    return @{ @"version": @"0.7.0", @"architecture": @"WaveNet", @"sample_rate": @(rate), @"metadata": @{ @"date": date, @"loudness": @(loudness) },
              @"config": @{ @"layers": @[ layer ], @"head": [NSNull null], @"head_scale": @(scale) }, @"weights": w };
}

int main (int argc, char** argv)
{
    @autoreleasepool
    {
        std::vector<const char*> files; int epochs = 100, delay = 0; unsigned seed = 0; bool stopWithInput = false; const char *check = nullptr, *loudnessFile = nullptr, *name = nullptr;
        for (int i = 1; i < argc; ++i)
        {
            const std::string s = argv[i]; const auto value = [&] { if (++i >= argc) fail (s + " needs a value"); return argv[i]; };
            if (s == "--epochs") epochs = std::atoi (value()); else if (s == "--seed") seed = (unsigned) std::atoi (value());
            else if (s == "--delay") delay = std::atoi (value()); else if (s == "--stop-with-stdin") stopWithInput = true;
            else if (s == "--name") name = value();
            else if (s == "--check") check = value(); else if (s == "--loudness") loudnessFile = value(); else files.push_back (argv[i]);
        }
        if (files.size() != 3) fail ("usage: CurveNamTrainer input.wav target.wav out.nam [options]");
        if (epochs < 1) fail ("there have to be epochs");

        if (stopWithInput)
            std::thread ([] { char c[64]; while (read (STDIN_FILENO, c, sizeof (c)) > 0) {} std::_Exit (2); }).detach();
        // The Mac doesn't go to sleep meanwhile by itself, nor is this slowed down as an app nobody's using
        id activity = [[NSProcessInfo processInfo] beginActivityWithOptions: NSActivityUserInitiated reason: @"Training a model"];

        auto x = readWav (files[0]), y = readWav (files[1]);
        if (x.size() != y.size() || x.size() != NamCaptureSignal::totalLength) fail ("the files aren't the training sound and an equally long target");
        const int rf = receptiveField(), n = (int) x.size(), inLength = rf - 1 + window;
        if (rf != NamCaptureSignal::modelMemory) fail ("the network and the sound don't go together");
        // Lined up: what y has at t + delay answers x at t
        std::vector<float> lined ((size_t) n);
        for (int t = 0; t < n; ++t) lined[(size_t) t] = t + delay >= 0 && t + delay < n ? y[(size_t) (t + delay)] : 0.0f;
        y.swap (lined);
        const int trainEnd = n - validationLength;
        double power = 0; for (int t = trainStart; t < trainEnd; ++t) power += (double) y[(size_t) t] * y[(size_t) t];
        const float outputGain = (float) (std::sqrt (power / (trainEnd - trainStart)) * std::pow (10.0, 18.0 / 20.0));   // the target is learned at -18 dB RMS
        if (! (outputGain > 1.0e-6f)) fail ("the target is silent");
        for (auto& v : y) v /= outputGain;

        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (device == nil) fail ("this Mac has no graphics processor to train on");
        id<MTLCommandQueue> queue = [device newCommandQueue];
        MPSGraph* g = [MPSGraph new];
        std::mt19937 random (seed);
        std::vector<Net> nets; nets.emplace_back (3); nets.emplace_back (8);

        std::vector<std::vector<float>> start;
        for (auto& net : nets) start.push_back (net.randomWeights (random));
        if (check != nullptr)
        {
            NSDictionary* m = [NSJSONSerialization JSONObjectWithData: [NSData dataWithContentsOfFile: @(check)] options: 0 error: nil];
            for (size_t i = 0; i < 2; ++i)
            {
                NSArray* w = m[@"config"][@"submodels"][i][@"model"][@"weights"];
                if ((int) w.count != nets[i].count + 1) fail ("not a model of this design");
                for (int j = 0; j < nets[i].count; ++j) start[i][(size_t) j] = [w[(NSUInteger) j] floatValue];
                // the head takes the gain: ours is applied apart
                const float ratio = [w.lastObject floatValue] / (headScale * outputGain);
                for (int j = nets[i].count - headKernel * nets[i].channels - 1; j < nets[i].count; ++j) start[i][(size_t) j] *= ratio;
            }
        }

        Tensor px = [g placeholderWithShape: @[ @(batch), @1, @1, @(inLength) ] dataType: MPSDataTypeFloat32 name: @"x"];
        Tensor py = [g placeholderWithShape: @[ @(batch), @1, @1, @(window) ] dataType: MPSDataTypeFloat32 name: @"y"];
        Tensor prate = [g placeholderWithShape: @[ @1 ] dataType: MPSDataTypeFloat32 name: @"rate"], pm = [g placeholderWithShape: @[ @1 ] dataType: MPSDataTypeFloat32 name: @"m"],
               pv = [g placeholderWithShape: @[ @1 ] dataType: MPSDataTypeFloat32 name: @"v"];
        Tensor vx = [g placeholderWithShape: @[ @1, @1, @1, @(validationLength) ] dataType: MPSDataTypeFloat32 name: @"vx"];

        std::vector<Spectrum> spectra;
        std::vector<Tensor> targets;
        spectra = { Spectrum (g, 1024, 120, 600), Spectrum (g, 2048, 240, 1200), Spectrum (g, 512, 50, 240) };
        for (auto& s : spectra) targets.push_back (s.magnitudes (g, py));

        std::vector<Tensor> losses, validation;
        NSMutableArray<MPSGraphOperation*>* updates = [NSMutableArray array];
        for (size_t i = 0; i < 2; ++i)
        {
            auto& net = nets[i];
            net.makeVariables (g, start[i]);
            validation.push_back (net.run (g, vx, validationLength));
            Tensor out = net.run (g, px, inLength);
            Tensor square = [g squareWithTensor: [g subtractionWithPrimaryTensor: out secondaryTensor: py name: nil] name: nil];
            Tensor loss = [g reshapeTensor: [g meanOfTensor: square axes: @[ @0, @1, @2, @3 ] name: nil] withShape: @[ @1 ] name: nil];
            for (size_t s = 0; s < spectra.size(); ++s)
                loss = [g additionWithPrimaryTensor: loss secondaryTensor: [g multiplicationWithPrimaryTensor: spectra[s].loss (g, spectra[s].magnitudes (g, out), targets[s])
                                                                                               secondaryTensor: scalar (g, spectralWeight / 3.0) name: nil] name: nil];
            losses.push_back (loss);

            NSMutableArray<Tensor>* wanted = [NSMutableArray array];
            // The last layer's mix goes nowhere, so its weights have no gradient: they stay as they started
            const size_t unused = net.tensors.size() - 4;
            for (size_t t = 0; t < net.tensors.size(); ++t) if (t != unused && t != unused + 1) [wanted addObject: net.tensors[t]];
            NSDictionary<Tensor, Tensor>* gradients = [g gradientForPrimaryTensor: loss withTensors: wanted name: nil];
            NSMutableArray<Tensor>* flat = [NSMutableArray array];
            for (size_t t = 0; t < net.tensors.size(); ++t)
                [flat addObject: t == unused || t == unused + 1 ? [g constantWithScalar: 0 shape: @[ @(net.channels * (t == unused ? net.channels : 1)) ] dataType: MPSDataTypeFloat32]
                                                                : [g reshapeTensor: gradients[net.tensors[t]] withShape: @[ @-1 ] name: nil]];
            Tensor gradient = [g concatTensors: flat dimension: 0 name: nil];

            // Adam
            const auto mul = [&] (Tensor a, Tensor b) { return [g multiplicationWithPrimaryTensor: a secondaryTensor: b name: nil]; };
            const auto plus = [&] (Tensor a, Tensor b) { return [g additionWithPrimaryTensor: a secondaryTensor: b name: nil]; };
            const auto over = [&] (Tensor a, Tensor b) { return [g divisionWithPrimaryTensor: a secondaryTensor: b name: nil]; };
            Tensor w = [g readVariable: net.variable name: nil];
            gradient = plus (gradient, mul (w, scalar (g, 3.17e-7)));
            Tensor m = plus (mul ([g readVariable: net.momentum name: nil], scalar (g, 0.9)), mul (gradient, scalar (g, 0.1)));
            Tensor v = plus (mul ([g readVariable: net.velocity name: nil], scalar (g, 0.999)), mul ([g squareWithTensor: gradient name: nil], scalar (g, 0.001)));
            Tensor step = over (mul (prate, over (m, pm)), plus ([g squareRootWithTensor: over (v, pv) name: nil], scalar (g, 1.0e-8)));
            [updates addObject: [g assignVariable: net.momentum withValueOfTensor: m name: nil]];
            [updates addObject: [g assignVariable: net.velocity withValueOfTensor: v name: nil]];
            [updates addObject: [g assignVariable: net.variable withValueOfTensor: [g subtractionWithPrimaryTensor: w secondaryTensor: step name: nil] name: nil]];
        }

        const auto data = [&] (const float* p, Shape shape) -> MPSGraphTensorData*
        {
            NSUInteger count = 1; for (NSNumber* s in shape) count *= s.unsignedIntegerValue;
            return [[MPSGraphTensorData alloc] initWithMTLBuffer: [device newBufferWithBytes: p length: count * 4 options: MTLResourceStorageModeShared] shape: shape dataType: MPSDataTypeFloat32];
        };
        const auto floats = [] (MPSGraphTensorData* t, size_t count) { std::vector<float> v (count); [[t mpsndarray] readBytes: v.data() strideBytes: nil]; return v; };

        MPSGraphTensorData* held = data (x.data() + trainEnd, vx.shape);
        const auto validate = [&] (double* errors, bool keep)
        {
            NSMutableArray* get = [NSMutableArray array];
            for (size_t i = 0; i < 2; ++i) { [get addObject: validation[i]]; [get addObject: [g readVariable: nets[i].variable name: nil]]; }
            auto* got = [g runWithMTLCommandQueue: queue feeds: @{ vx: held } targetTensors: get targetOperations: nil];
            for (size_t i = 0; i < 2; ++i)
            {
                const auto p = floats (got[validation[i]], (size_t) (validationLength - rf + 1));
                double e = 0, s = 0;
                for (size_t t = 0; t < p.size(); ++t) { const double r = y[(size_t) (trainEnd + rf - 1) + t]; e += (p[t] - r) * (p[t] - r); s += r * r; }
                errors[i] = e / s;
                if (keep && errors[i] < nets[i].bestError) { nets[i].bestError = errors[i]; nets[i].best = floats (got[get[i * 2 + 1]], (size_t) nets[i].count); }
            }
        };

        double errors[2];
        if (check != nullptr) { validate (errors, false); std::printf ("small %.5f full %.5f\n", errors[0], errors[1]); return 0; }

        // The windows it learns from, shuffled each epoch
        std::vector<int> order ((size_t) ((trainEnd - trainStart - rf + 1) / window));
        std::iota (order.begin(), order.end(), 0);
        const int steps = (int) order.size() / batch;
        const auto began = std::chrono::steady_clock::now();
        const auto seconds = [&] { return std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count(); };
        dispatch_semaphore_t ahead = dispatch_semaphore_create (2);
        double learning = 0.004; long step = 0;
        std::vector<float> bx ((size_t) (batch * inLength)), by ((size_t) (batch * window));
        for (int epoch = 1; epoch <= epochs; ++epoch, learning *= 0.994)
        {
            std::shuffle (order.begin(), order.end(), random);
            for (int s = 0; s < steps; ++s) @autoreleasepool
            {
                for (int b = 0; b < batch; ++b)
                {
                    const int at = trainStart + order[(size_t) (s * batch + b)] * window;
                    std::copy_n (x.begin() + at, inLength, bx.begin() + (std::ptrdiff_t) b * inLength);
                    std::copy_n (y.begin() + at + rf - 1, window, by.begin() + (std::ptrdiff_t) b * window);
                }
                ++step;
                const float r = (float) learning, m = (float) (1 - std::pow (0.9, step)), v = (float) (1 - std::pow (0.999, step));
                dispatch_semaphore_wait (ahead, DISPATCH_TIME_FOREVER);
                auto* d = [MPSGraphExecutionDescriptor new];
                d.completionHandler = ^(MPSGraphTensorDataDictionary*, NSError* e) { if (e != nil) fail (e.localizedDescription.UTF8String); dispatch_semaphore_signal (ahead); };
                [g runAsyncWithMTLCommandQueue: queue feeds: @{ px: data (bx.data(), px.shape), py: data (by.data(), py.shape), prate: data (&r, @[ @1 ]), pm: data (&m, @[ @1 ]), pv: data (&v, @[ @1 ]) }
                                 targetTensors: @[ losses[0], losses[1] ] targetOperations: updates executionDescriptor: d];
            }
            validate (errors, true);
            if (! std::isfinite (errors[0] + errors[1])) fail ("training diverged");
            std::printf ("%d %.1f %.5f %.5f\n", epoch, seconds(), errors[0], errors[1]); std::fflush (stdout);
        }

        // How loud each is, for Normalized: its RMS level on NAM's own test sound, or on the validation part without it
        double loudness[2];
        {
            const auto l = loudnessFile != nullptr ? readWav (loudnessFile) : std::vector<float> (x.begin() + trainEnd, x.end());
            const int length = (int) l.size() + rf - 1;
            std::vector<float> padded ((size_t) (rf - 1)); padded.insert (padded.end(), l.begin(), l.end());
            MPSGraph* h = [MPSGraph new];
            Tensor in = [h placeholderWithShape: @[ @1, @1, @1, @(length) ] dataType: MPSDataTypeFloat32 name: nil];
            for (size_t i = 0; i < 2; ++i)
            {
                Net net (nets[i].channels); net.makeVariables (h, nets[i].best);
                Tensor out = net.run (h, in, length);
                const auto p = floats ([h runWithMTLCommandQueue: queue feeds: @{ in: data (padded.data(), in.shape) } targetTensors: @[ out ] targetOperations: nil][out], l.size());
                double s = 0; for (float v : p) s += (double) v * v;
                loudness[i] = 10 * std::log10 (s / (double) p.size()) + 20 * std::log10 ((double) outputGain);
            }
        }

        NSDateComponents* c = [[NSCalendar calendarWithIdentifier: NSCalendarIdentifierGregorian] components: NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay | NSCalendarUnitHour | NSCalendarUnitMinute | NSCalendarUnitSecond fromDate: [NSDate date]];
        NSDictionary* date = @{ @"year": @(c.year), @"month": @(c.month), @"day": @(c.day), @"hour": @(c.hour), @"minute": @(c.minute), @"second": @(c.second) };
        NSDictionary* model = @{ @"version": @"0.7.0", @"architecture": @"SlimmableContainer", @"sample_rate": @(rate), @"weights": @[],
            @"config": @{ @"submodels": @[ @{ @"max_value": @0.5, @"model": modelJson (nets[0], outputGain, loudness[0], date) },
                                           @{ @"max_value": @1.0, @"model": modelJson (nets[1], outputGain, loudness[1], date) } ] } };
        NSMutableDictionary* about = [@{ @"date": date, @"loudness": @(loudness[1]), @"training": @{ @"validation_esr": @(nets[1].bestError) } } mutableCopy];
        if (name != nullptr) about[@"name"] = @(name);
        NSMutableDictionary* named = [model mutableCopy]; named[@"metadata"] = about;
        NSError* e = nil;
        if (! [[NSJSONSerialization dataWithJSONObject: named options: 0 error: &e] writeToFile: @(files[2]) options: NSDataWritingAtomic error: &e]) fail (e.localizedDescription.UTF8String);
        std::printf ("done %.1f s, best small %.5f full %.5f, loudness %.2f dB\n", seconds(), nets[0].bestError, nets[1].bestError, loudness[1]);
        [[NSProcessInfo processInfo] endActivity: activity];
    }
    return 0;
}
