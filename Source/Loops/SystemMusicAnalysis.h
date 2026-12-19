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

#include <JuceHeader.h>

namespace Loops::SystemMusicAnalysis
{
/** What the system's music analysis found in a file: a tempo of 0 and a key root of -1 when not
    found; how much of the time drums, and pitched parts (bass and other instruments), play, from 0
    to 1, or -1 if it didn't say. */
struct Result
{
    double tempo = 0;
    int keyRoot = -1;
    bool minor = false;
    double drums = -1, pitched = -1;
};

/** Whether this system has it (macOS 27 and later), and Curve was built with it. */
bool isAvailable();

/** Analyzes a file, blocking until done (a second or so): call it on a worker thread. False if it
    couldn't, took too long, or `keepGoing` turned false meanwhile (it's given up on at once). */
bool analyze (const juce::File&, Result&, const std::atomic<bool>* keepGoing = nullptr);
} // namespace Loops::SystemMusicAnalysis
