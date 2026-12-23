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

// Without ARC, as the rest of Curve's Objective-C++ is built

#include "ChordModel.h"
#include "ChordDsp.h"

#import <CoreML/CoreML.h>

#include <cstring>

struct ChordModel::Impl
{
    MLModel* model = nil;
    MLMultiArray* input = nil;
    bool neuralEngine = false;
    std::string error;

    ~Impl()    { clear(); }

    void clear()
    {
        [model release];
        [input release];
        model = nil;
        input = nil;
        neuralEngine = false;
    }

    MLModel* open (const std::string& path, MLComputeUnits units)
    {
        MLModelConfiguration* config = [[[MLModelConfiguration alloc] init] autorelease];
        config.computeUnits = units;
        NSError* problem = nil;
        NSString* name = [NSString stringWithUTF8String: path.c_str()];
        NSURL* url = [NSURL fileURLWithPath: name != nil ? name : @""];
        MLModel* opened = [MLModel modelWithContentsOfURL: url configuration: config error: &problem];

        if (opened == nil)
            error = problem != nil ? problem.localizedDescription.UTF8String : "The model couldn't be opened";

        return [opened retain];
    }

    static bool predict (MLModel* with, MLMultiArray* input, const float* features, float* out, std::string& error)
    {
        @autoreleasepool
        {
            std::memcpy (input.dataPointer, features, sizeof (float) * (size_t) (ChordDsp::numFrames * ChordDsp::numBins));

            NSError* problem = nil;
            MLDictionaryFeatureProvider* provider = [[[MLDictionaryFeatureProvider alloc]
                initWithDictionary: @{ @"features": [MLFeatureValue featureValueWithMultiArray: input] } error: &problem] autorelease];
            id<MLFeatureProvider> result = provider != nil ? [with predictionFromFeatures: provider error: &problem] : nil;
            MLMultiArray* values = [result featureValueForName: @"scores"].multiArrayValue;

            if (values == nil || values.count != ChordDsp::numFrames * ChordDsp::numChords)
            {
                error = problem != nil ? problem.localizedDescription.UTF8String : "The model gave no answer";
                return false;
            }

            // The Neural Engine pads its rows, so by the strides rather than as one block
            const NSInteger frameStride = values.strides[1].integerValue, chordStride = values.strides[2].integerValue;
            if (values.dataType != MLMultiArrayDataTypeFloat32)
            {
                error = "The model's answer isn't in single precision";
                return false;
            }

            __block bool finite = true;
            [values getBytesWithHandler: ^(const void* bytes, NSInteger)
            {
                const auto* p = static_cast<const float*> (bytes);
                for (int f = 0; f < ChordDsp::numFrames; ++f)
                    for (int c = 0; c < ChordDsp::numChords; ++c)
                    {
                        const float v = p[f * frameStride + c * chordStride];
                        finite = finite && std::isfinite (v);
                        out[f * ChordDsp::numChords + c] = v;
                    }
            }];

            if (! finite)
            {
                error = "The model's answer isn't finite";
                return false;
            }

            // The log softmax is done here, as half precision hasn't the range for it
            for (int f = 0; f < ChordDsp::numFrames; ++f)
            {
                float* const row = out + f * ChordDsp::numChords;
                const float top = *std::max_element (row, row + ChordDsp::numChords);
                double sum = 0.0;
                for (int c = 0; c < ChordDsp::numChords; ++c) sum += std::exp ((double) (row[c] - top));
                for (int c = 0; c < ChordDsp::numChords; ++c) row[c] -= top + (float) std::log (sum);
            }

            return true;
        }
    }

    // Opens it if there's a Neural Engine, and Core ML puts every operation of it there
    MLModel* openOnNeuralEngine (const std::string& path)
    {
        bool present = false;
        for (id<MLComputeDeviceProtocol> device in MLAllComputeDevices())
            present = present || [(NSObject*) device isKindOfClass: [MLNeuralEngineComputeDevice class]];

        if (! present)
            return nil;

        if (@available (macOS 14.4, *))
        {
            MLModelConfiguration* config = [[[MLModelConfiguration alloc] init] autorelease];
            config.computeUnits = MLComputeUnitsCPUAndNeuralEngine;
            NSString* name = [NSString stringWithUTF8String: path.c_str()];
            __block MLComputePlan* plan = nil;
            dispatch_semaphore_t done = dispatch_semaphore_create (0);

            [MLComputePlan loadContentsOfURL: [NSURL fileURLWithPath: name != nil ? name : @""] configuration: config
                           completionHandler: ^(MLComputePlan* made, NSError*)
            {
                plan = [made retain];
                dispatch_semaphore_signal (done);
            }];
            dispatch_semaphore_wait (done, DISPATCH_TIME_FOREVER);
            dispatch_release (done);
            [plan autorelease];

            int onIt = 0;
            for (MLModelStructureProgramOperation* operation in plan.modelStructure.program.functions[@"main"].block.operations)
                if (MLComputePlanDeviceUsage* usage = [plan computeDeviceUsageForMLProgramOperation: operation]; usage != nil)    // nil for constants
                {
                    if (! [(NSObject*) usage.preferredComputeDevice isKindOfClass: [MLNeuralEngineComputeDevice class]])
                        return nil;
                    ++onIt;
                }

            if (onIt == 0)
                return nil;
        }

        return open (path, MLComputeUnitsCPUAndNeuralEngine);     // before 14.4, just that there's one has to do
    }
};

ChordModel::ChordModel() : impl (std::make_unique<Impl>()) {}
ChordModel::~ChordModel() = default;

bool ChordModel::isOnNeuralEngine() const noexcept            { return impl->neuralEngine; }
const std::string& ChordModel::getError() const noexcept      { return impl->error; }

bool ChordModel::load (const std::string& folder, Use use)
{
    @autoreleasepool
    {
        impl->clear();
        impl->error.clear();

        NSError* problem = nil;
        impl->input = [[MLMultiArray alloc] initWithShape: @[ @1, @(ChordDsp::numFrames), @(ChordDsp::numBins) ]
                                                 dataType: MLMultiArrayDataTypeFloat32 error: &problem];
        if (impl->input == nil)
        {
            impl->error = "There isn't the memory for the model's input";
            return false;
        }

        if (use != Use::cpu)
            impl->model = impl->openOnNeuralEngine (folder + "/ChordsNeuralEngine.mlmodelc");
        impl->neuralEngine = impl->model != nil;

        if (impl->model == nil && use != Use::neuralEngine)
            impl->model = impl->open (folder + "/ChordsCpu.mlmodelc", MLComputeUnitsCPUOnly);
        else if (impl->model == nil && impl->error.empty())
            impl->error = "The model wouldn't run on a Neural Engine";

        if (impl->model != nil)
            impl->error.clear();
        return impl->model != nil;
    }
}

bool ChordModel::run (const float* features, float* logProbabilities)
{
    return impl->model != nil && Impl::predict (impl->model, impl->input, features, logProbabilities, impl->error);
}
