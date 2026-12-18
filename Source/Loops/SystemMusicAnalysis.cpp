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


#include "SystemMusicAnalysis.h"

// Built with the Swift bridge (SystemMusicAnalysis.swift) when the build has a Swift compiler; without
// it, the system's analysis is simply unavailable and Curve's own detection does the work
#if CURVE_SYSTEM_MUSIC_ANALYSIS
extern "C" int curveSystemMusicAnalysisAvailable();
extern "C" int curveSystemMusicAnalyze (const char* path, double* out);
#endif

namespace Loops::SystemMusicAnalysis
{
bool isAvailable()
{
   #if CURVE_SYSTEM_MUSIC_ANALYSIS
    static const bool available = curveSystemMusicAnalysisAvailable() != 0;
    return available;
   #else
    return false;
   #endif
}

bool analyze (const juce::File& file, Result& result)
{
    result = {};

   #if CURVE_SYSTEM_MUSIC_ANALYSIS
    if (! isAvailable())
        return false;

    double out[5] {};

    if (curveSystemMusicAnalyze (file.getFullPathName().toRawUTF8(), out) == 0)
        return false;

    result.tempo = out[0];
    result.keyRoot = (int) out[1];
    result.minor = out[2] > 0.5;
    result.drums = out[3];
    result.pitched = out[4];
    return true;
   #else
    juce::ignoreUnused (file);
    return false;
   #endif
}
} // namespace Loops::SystemMusicAnalysis
