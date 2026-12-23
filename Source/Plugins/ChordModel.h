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

#pragma once

#include <memory>
#include <string>

/**
    The neural network behind the chord detection (see ChordDsp.h), run by Core ML: the bi-directional
    transformer of Park et al. (ISMIR 2019). Takes ChordDsp::ConstantQ's log magnitudes and gives log
    probabilities.

    In two forms, as tests/chord-reference/make_model.py writes them, both with 8-bit weights:
    ChordsNeuralEngine.mlmodelc computes in half precision, all the Neural Engine does, and
    ChordsCpu.mlmodelc in single. Only one is loaded: in half precision on the CPU it gives wrong chords,
    so the first is used only if Core ML says that all of it will run on the Neural Engine.

    Loading takes a moment, and run() blocks for a millisecond or two: neither is for the audio thread.
*/
class ChordModel
{
public:
    enum class Use { best, neuralEngine, cpu };

    ChordModel();
    ~ChordModel();

    /** False if it couldn't, and why in getError(). */
    bool load (const std::string& folder, Use use = Use::best);

    /** ChordDsp::numFrames x numBins in, numFrames x numChords out. */
    bool run (const float* features, float* logProbabilities);

    bool isOnNeuralEngine() const noexcept;
    const std::string& getError() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;

    ChordModel (const ChordModel&) = delete;
    ChordModel& operator= (const ChordModel&) = delete;
};
